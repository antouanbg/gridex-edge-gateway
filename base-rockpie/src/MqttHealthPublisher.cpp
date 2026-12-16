#include "gridex/rockpie/MqttHealthPublisher.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string_view>
#include <utility>

#ifdef GRIDEX_WITH_MOSQUITTO
#include <mosquitto.h>
#ifndef _WIN32
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#endif
#endif

namespace gridex::rockpie {
namespace {

struct BrokerEndpoint {
    std::string host;
    int port{8883};
};

std::string jsonString(std::string_view value) {
    std::ostringstream output;
    output << '"';
    for (const auto character : value) {
        switch (character) {
            case '"': output << "\\\""; break;
            case '\\': output << "\\\\"; break;
            case '\n': output << "\\n"; break;
            case '\r': output << "\\r"; break;
            case '\t': output << "\\t"; break;
            default:
                if (static_cast<unsigned char>(character) < 0x20U) {
                    output << "\\u00" << std::hex << std::setw(2)
                           << std::setfill('0')
                           << static_cast<int>(static_cast<unsigned char>(character))
                           << std::dec << std::setfill(' ');
                } else {
                    output << character;
                }
        }
    }
    output << '"';
    return output.str();
}

std::string timestamp(std::chrono::system_clock::time_point now = std::chrono::system_clock::now()) {
    const auto seconds = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &seconds);
#else
    gmtime_r(&seconds, &utc);
#endif
    std::ostringstream output;
    output << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return output.str();
}

const char* jsonBoolean(bool value) { return value ? "true" : "false"; }

#ifdef GRIDEX_WITH_MOSQUITTO
std::string topicPart(std::string_view value) {
    if (value.empty() || value.find_first_of("/+#") != std::string_view::npos) {
        return {};
    }
    return std::string{value};
}

bool parseBrokerUrl(std::string_view url, BrokerEndpoint& output) {
    constexpr std::string_view prefix{"mqtts://"};
    if (!url.starts_with(prefix)) return false;
    const auto endpoint = url.substr(prefix.size());
    const auto separator = endpoint.rfind(':');
    if (separator == std::string_view::npos || separator == 0U ||
        separator + 1U >= endpoint.size()) return false;
    try {
        const auto port = std::stoi(std::string{endpoint.substr(separator + 1U)});
        if (port < 1 || port > 65535) return false;
        output = BrokerEndpoint{.host = std::string{endpoint.substr(0, separator)}, .port = port};
        return true;
    } catch (...) {
        return false;
    }
}

std::string readSecretFile(const std::string& path) {
    if (path.empty()) return {};
    std::ifstream input(path);
    std::string value;
    std::getline(input, value);
    return value;
}
#endif

}  // namespace

MqttHealthPublisher::MqttHealthPublisher(MqttHealthPublisherConfig config)
    : config_(std::move(config)) {
#ifdef GRIDEX_WITH_MOSQUITTO
    BrokerEndpoint endpoint;
    if (!configured() || !parseBrokerUrl(config_.brokerUrl, endpoint) ||
        config_.caFile.empty()) return;
    if (config_.clientCertificateFile.empty() != config_.clientKeyFile.empty()) return;
    if (mosquitto_lib_init() != MOSQ_ERR_SUCCESS) return;
    libraryInitialized_ = true;
    try {
        worker_ = std::thread(&MqttHealthPublisher::run, this, endpoint.host, endpoint.port);
    } catch (...) {
        mosquitto_lib_cleanup();
        throw;
    }
#endif
}

MqttHealthPublisher::~MqttHealthPublisher() {
#ifdef GRIDEX_WITH_MOSQUITTO
    {
        std::lock_guard lock(clientMutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    if (worker_.joinable()) worker_.join();
    if (libraryInitialized_) mosquitto_lib_cleanup();
#endif
}

bool MqttHealthPublisher::configured() const noexcept {
    return !config_.brokerUrl.empty() && !config_.topicPrefix.empty() &&
        !config_.clientId.empty();
}

bool MqttHealthPublisher::connected() const noexcept {
    return connected_;
}

#ifdef GRIDEX_WITH_MOSQUITTO
void MqttHealthPublisher::run(const std::string& host, int port) {
#ifndef _WIN32
    // OpenSSL may write to a reset socket while handling a TLS error. Handle
    // EPIPE in this worker, without changing process-wide signal dispositions.
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGPIPE);
    if (pthread_sigmask(SIG_BLOCK, &blocked, nullptr) != 0) {
        std::cerr << "{\"mqtt_signal_setup_failed\":true}\n";
        return;
    }
#endif
    constexpr std::array delays{5, 10, 30, 60};
    std::size_t step = 0;
    while (!stopping_) {
        bool accepted = false;
        const int result = runSession(host, port, accepted);
        if (stopping_) break;
        if (accepted) step = 0;
        const int delay = delays[step];
        std::cerr << "{\"mqtt_session_error\":" << result
                  << ",\"retry_seconds\":" << delay << "}\n";
        std::unique_lock lock(clientMutex_);
        wake_.wait_for(lock, std::chrono::seconds(delay), [this] { return stopping_.load(); });
        step = std::min(step + 1, delays.size() - 1);
    }
}

int MqttHealthPublisher::runSession(const std::string& host, int port, bool& accepted) {
    // Own the network loop. A fatal TLS error can terminate libmosquitto's
    // automatic loop even though the gateway and local polling remain alive.
    std::unique_ptr<mosquitto, decltype(&mosquitto_destroy)> session(
        mosquitto_new(config_.clientId.c_str(), true, this), mosquitto_destroy);
    auto* client = session.get();
    if (!client) return MOSQ_ERR_NOMEM;
    int rc = mosquitto_threaded_set(client, true);
    if (rc != MOSQ_ERR_SUCCESS) return rc;
    const bool mutualTls = !config_.clientCertificateFile.empty();
    rc = mosquitto_tls_set(client, config_.caFile.c_str(), nullptr,
        mutualTls ? config_.clientCertificateFile.c_str() : nullptr,
        mutualTls ? config_.clientKeyFile.c_str() : nullptr, nullptr);
    if (rc != MOSQ_ERR_SUCCESS) return rc;
    rc = mosquitto_tls_insecure_set(client, false);
    if (rc != MOSQ_ERR_SUCCESS) return rc;
    const auto password = readSecretFile(config_.passwordFile);
    if (!config_.passwordFile.empty() && password.empty()) return MOSQ_ERR_AUTH;
    if (!config_.username.empty() || !password.empty()) {
        rc = mosquitto_username_pw_set(client, config_.username.c_str(),
                                      password.empty() ? nullptr : password.c_str());
        if (rc != MOSQ_ERR_SUCCESS) return rc;
    }
    mosquitto_connect_callback_set(client, [](mosquitto* c, void* ctx, int result) {
        MqttHealthPublisher::onConnect(c, ctx, result);
    });
    mosquitto_disconnect_callback_set(client, [](mosquitto* c, void* ctx, int result) {
        MqttHealthPublisher::onDisconnect(c, ctx, result);
    });
    rc = mosquitto_connect(client, host.c_str(), port, 30);
    if (rc != MOSQ_ERR_SUCCESS) return rc;
#ifdef SO_NOSIGPIPE
    // Darwin can deliver SIGPIPE outside the sending thread.
    const int enabled = 1;
    if (setsockopt(mosquitto_socket(client), SOL_SOCKET, SO_NOSIGPIPE,
                   &enabled, sizeof(enabled)) != 0) return MOSQ_ERR_ERRNO;
#endif
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!stopping_) {
        rc = mosquitto_loop(client, 100, 1);
        if (rc != MOSQ_ERR_SUCCESS) break;
        if (connected_) {
            accepted = true;
        } else if (accepted || std::chrono::steady_clock::now() >= deadline) {
            rc = accepted ? MOSQ_ERR_CONN_LOST : MOSQ_ERR_TIMEOUT;
            break;
        }
    }
    {
        // Detach before destroying the session. Never hold this mutex across
        // network I/O or callbacks. Producers can only enqueue on a live client.
        std::lock_guard lock(clientMutex_);
        connected_ = false;
        client_ = nullptr;
    }
    if (stopping_) (void)mosquitto_disconnect(client);
    return rc;
}

bool MqttHealthPublisher::publish(const std::string& topic, const std::string& payload,
                                  bool retain) noexcept {
    std::lock_guard lock(clientMutex_);
    if (!client_ || !connected_ || stopping_) return false;
    return mosquitto_publish(static_cast<mosquitto*>(client_), nullptr, topic.c_str(),
        static_cast<int>(payload.size()), payload.c_str(), 1, retain) == MOSQ_ERR_SUCCESS;
}
#endif

std::string MqttHealthPublisher::healthPayload(const EdgeHealthMessage& message) {
    std::ostringstream output;
    output << "{\"schemaVersion\":1,\"observedAt\":" << jsonString(timestamp())
           << ",\"gatewayId\":" << jsonString(message.gatewayId)
           << ",\"state\":" << jsonString(message.state)
           << ",\"pcsHeartbeatOk\":" << jsonBoolean(message.pcsHeartbeatOk)
           << ",\"controlReady\":" << jsonBoolean(message.controlReady)
           << ",\"safeMode\":" << jsonBoolean(message.safeMode)
           << ",\"northboundReady\":" << jsonBoolean(message.northboundReady)
           << ",\"nodeOnlineCount\":" << message.nodeOnlineCount
           << ",\"nodeTotal\":" << message.nodeTotal
           << ",\"cpuTemperatureC\":";
    if (message.cpuTemperatureC && std::isfinite(*message.cpuTemperatureC)
        && *message.cpuTemperatureC >= -40.0 && *message.cpuTemperatureC <= 150.0) {
        output << *message.cpuTemperatureC;
    } else {
        output << "null";
    }
    output << "}";
    return output.str();
}

std::string MqttHealthPublisher::nodeTelemetryPayload(
    std::size_t slot, const MbusNodeTelemetry& sample) {
    std::ostringstream output;
    output << "{\"schemaVersion\":1,\"observedAt\":" << jsonString(timestamp())
           << ",\"slot\":" << slot
           << ",\"nodeAddress\":" << static_cast<unsigned int>(sample.address)
           << ",\"nodeType\":" << sample.nodeType
           << ",\"nodeState\":" << sample.nodeState
           << ",\"driverId\":" << sample.driverId
           << ",\"online\":" << jsonBoolean(sample.online)
           << ",\"lastSuccessfulContactAt\":"
           << (sample.lastSuccessfulContact == std::chrono::system_clock::time_point{}
               ? "null" : jsonString(timestamp(sample.lastSuccessfulContact)))
           << ",\"quality\":" << sample.quality
           << ",\"actualPowerKw\":" << sample.actualPowerKw
           << ",\"energyWh\":" << sample.energyWh
           << ",\"deviceState\":" << sample.deviceState
           << ",\"alarmBits\":" << sample.alarmBits
           << ",\"heartbeat\":" << sample.heartbeat
           << ",\"pollStatus\":" << static_cast<std::uint16_t>(sample.pollStatus)
           << ",\"consecutiveFailures\":" << sample.consecutiveFailures
           << ",\"ethernetStatus\":" << sample.ethernetStatus
           << ",\"modbusTcpStatus\":" << sample.modbusTcpStatus
           << ",\"driverReady\":" << sample.driverReady
           << ",\"deviceBusStatus\":" << sample.deviceBusStatus
           << ",\"watchdogStatus\":" << sample.watchdogStatus
           << ",\"recoveryCount\":" << sample.recoveryCount
           << ",\"lastError\":" << sample.lastError << "}";
    return output.str();
}

std::string MqttHealthPublisher::systemTelemetryPayload(
    const std::string& gatewayId, const std::string& bootId, std::uint64_t sequence,
    const std::vector<SystemTelemetrySample>& samples) {
    std::ostringstream output;
    output << "{\"schemaVersion\":1,\"observedAt\":" << jsonString(timestamp())
           << ",\"gatewayId\":" << jsonString(gatewayId)
           << ",\"bootId\":" << jsonString(bootId) << ",\"sequence\":" << sequence << ",\"samples\":[";
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (i) output << ',';
        output << "{\"sensorId\":" << jsonString(samples[i].sensorId)
               << ",\"value\":" << samples[i].value << ",\"unit\":" << jsonString(samples[i].unit) << '}';
    }
    output << "]}";
    return output.str();
}

bool MqttHealthPublisher::publishHealth(const EdgeHealthMessage& message) noexcept {
#ifdef GRIDEX_WITH_MOSQUITTO
    const auto siteId = topicPart(message.siteId);
    const auto gatewayId = topicPart(message.gatewayId);
    if (!connected() || siteId.empty() || gatewayId.empty()) return false;
    const auto topic = config_.topicPrefix + "/sites/" + siteId + "/edge/" + gatewayId + "/health";
    const auto payload = healthPayload(message);
    return publish(topic, payload, true);
#else
    (void)message;
    return false;
#endif
}

bool MqttHealthPublisher::publishNodeTelemetry(
    const std::string& siteId, const std::string& gatewayId, std::size_t slot,
    const MbusNodeTelemetry& sample) noexcept {
#ifdef GRIDEX_WITH_MOSQUITTO
    const auto site = topicPart(siteId);
    const auto gateway = topicPart(gatewayId);
    if (!connected() || site.empty() || gateway.empty() || slot == 0U) return false;
    const auto topic = config_.topicPrefix + "/sites/" + site + "/edge/" + gateway +
        "/nodes/" + std::to_string(slot) + "/telemetry";
    const auto payload = nodeTelemetryPayload(slot, sample);
    return publish(topic, payload, false);
#else
    (void)siteId;
    (void)gatewayId;
    (void)slot;
    (void)sample;
    return false;
#endif
}

bool MqttHealthPublisher::publishSystemTelemetry(
    const std::string& siteId, const std::string& gatewayId, const std::string& bootId,
    std::uint64_t sequence, const std::vector<SystemTelemetrySample>& samples) noexcept {
#ifdef GRIDEX_WITH_MOSQUITTO
    const auto site = topicPart(siteId), gateway = topicPart(gatewayId);
    if (!connected() || site.empty() || gateway.empty() || samples.empty()) return false;
    const auto topic = config_.topicPrefix + "/sites/" + site + "/edge/" + gateway + "/system/telemetry";
    const auto payload = systemTelemetryPayload(gatewayId, bootId, sequence, samples);
    return publish(topic, payload, false);
#else
    (void)siteId; (void)gatewayId; (void)bootId; (void)sequence; (void)samples; return false;
#endif
}

#ifdef GRIDEX_WITH_MOSQUITTO
void MqttHealthPublisher::onConnect(void* client, void* context, int result) noexcept {
    auto* publisher = static_cast<MqttHealthPublisher*>(context);
    if (publisher) {
        {
            std::lock_guard lock(publisher->clientMutex_);
            publisher->connected_ = result == MOSQ_ERR_SUCCESS && !publisher->stopping_;
            publisher->client_ = publisher->connected_ ? client : nullptr;
        }
        std::cerr << "{\"mqtt_connect_result\":" << result
                  << ",\"connected\":"
                  << (publisher->connected_ ? "true" : "false") << "}\n";
    }
}

void MqttHealthPublisher::onDisconnect(void*, void* context, int result) noexcept {
    auto* publisher = static_cast<MqttHealthPublisher*>(context);
    if (publisher) {
        publisher->connected_ = false;
        std::cerr << "{\"mqtt_disconnect_result\":" << result << "}\n";
    }
}
#endif

}  // namespace gridex::rockpie

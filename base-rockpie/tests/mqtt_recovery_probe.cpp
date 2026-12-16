#include "gridex/rockpie/MqttHealthPublisher.hpp"

#include <poll.h>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace gridex::rockpie;
    MqttHealthPublisher publisher({
        .brokerUrl = std::string("mqtts://127.0.0.1:") + argv[1],
        .clientId = "regression",
        .caFile = "ca.crt",
        .clientCertificateFile = "client.crt",
        .clientKeyFile = "client.key",
    });
    pollfd stop{0, POLLIN, 0};
    std::uint64_t tick = 0;
    while (poll(&stop, 1, 50) == 0) {
        ++tick;
        if (!publisher.connected()) continue;
        publisher.publishHealth({.siteId = "lab", .gatewayId = "test", .state = "ready"});
        publisher.publishSystemTelemetry("lab", "test", "boot", tick, {{"cpu", "C", 41.5}});
    }
}

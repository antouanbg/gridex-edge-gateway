"""Loopback-only MQTT peer. Require a real client certificate and actual QoS 1 data."""
import re
import select
import socket
import ssl
import struct
import subprocess
import sys
import time


def expect_retry(process, seconds):
    end = time.monotonic() + 13
    while time.monotonic() < end:
        if not select.select([process.stderr], [], [], max(0, end - time.monotonic()))[0]:
            break
        line = process.stderr.readline()
        if not line:
            raise RuntimeError(f"publisher exited unexpectedly: {process.wait()}")
        print(line.decode().strip(), flush=True)
        if b'retry_seconds' in line:
            if f'"retry_seconds":{seconds}}}'.encode() not in line:
                raise RuntimeError("incorrect backoff")
            return
    raise RuntimeError("publisher did not schedule recovery")


def receive(stream, length):
    data = b""
    while len(data) < length:
        part = stream.recv(length - len(data))
        if not part:
            raise RuntimeError("unexpected disconnect")
        data += part
    return data


def packet(stream):
    header = receive(stream, 1)[0]
    length = 0
    for shift in range(0, 28, 7):
        byte = receive(stream, 1)[0]
        length |= (byte & 127) << shift
        if byte < 128:
            return header, receive(stream, length)
    raise RuntimeError("bad MQTT packet")


def accept(listener, name="server"):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(name + ".crt", name + ".key")
    ctx.load_verify_locations("ca.crt")
    ctx.verify_mode = ssl.CERT_REQUIRED
    raw, _ = listener.accept()
    raw.settimeout(3)
    return ctx.wrap_socket(raw, server_side=True)


def check_session(stream, previous):
    header, data = packet(stream)
    if header != 0x10 or b"regression" not in data:
        raise RuntimeError("missing CONNECT")
    stream.sendall(b"\x20\x02\x00\x00")
    for kind, flags in [(b"health", 0x33), (b"system/telemetry", 0x32)]:
        header, data = packet(stream)
        end = 2 + int.from_bytes(data[:2], "big")
        if header != flags or data[2:end] != b"gridex/v1/sites/lab/edge/test/" + kind:
            raise RuntimeError("unexpected topic, retain flag or QoS")
        stream.sendall(b"\x40\x02" + data[end:end + 2])
    sequence = int(re.search(rb'"sequence":(\d+)', data[end + 2:]).group(1))
    if sequence <= previous or b'"value":41.5' not in data:
        raise RuntimeError("no fresh measurement")
    print("received sequence", sequence, flush=True)
    return sequence


with socket.socket() as listener:
    listener.bind(("127.0.0.1", 0))  # Initially bound but not listening.
    listener.settimeout(14)
    proc = subprocess.Popen([sys.argv[1], str(listener.getsockname()[1])],
                            stdin=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)
    try:
        expect_retry(proc, 5)
        listener.listen()
        try:
            with accept(listener, "wrong") as rejected:
                if rejected.recv(1):
                    raise RuntimeError("client accepted wrong broker identity")
        except ssl.SSLError:
            pass
        expect_retry(proc, 10)
        sequence = 0
        for failure in ("close", "reset", "close"):
            started = time.monotonic()
            with accept(listener) as peer:
                if time.monotonic() - started < (8 if not sequence else 4):
                    raise RuntimeError("unexpected extra connection or early retry")
                sequence = check_session(peer, sequence)
                if failure == "reset":
                    peer.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
            expect_retry(proc, 5)
        proc.stdin.close()  # Shutdown must interrupt the wait, not sleep for five seconds.
        if proc.wait(timeout=2) != 0:
            raise RuntimeError("publisher shutdown failed")
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()

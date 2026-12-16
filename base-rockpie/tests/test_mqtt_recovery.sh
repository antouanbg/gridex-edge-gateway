#!/bin/sh
set -eu
testdir=$(mktemp -d)
trap 'rm -rf "$testdir"' EXIT
cd "$testdir"
openssl=$1
"$openssl" req -x509 -newkey rsa:2048 -nodes -days 1 -subj /CN=test-ca \
    -keyout ca.key -out ca.crt 2>ca.log
for role in server client wrong; do
    "$openssl" req -new -newkey rsa:2048 -nodes -subj "/CN=$role" \
        -keyout "$role.key" -out "$role.csr" 2>req.log
    case "$role" in
        server) echo 'subjectAltName=IP:127.0.0.1' ;;
        wrong) echo 'subjectAltName=DNS:wrong.invalid' ;;
        client) echo 'extendedKeyUsage=clientAuth' ;;
    esac > extensions
    "$openssl" x509 -req -in "$role.csr" -CA ca.crt -CAkey ca.key -CAcreateserial \
        -out "$role.crt" -days 1 -extfile extensions
done
"$2" "$3" "$4"

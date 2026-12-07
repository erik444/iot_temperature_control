#!/usr/bin/env bash
# make-certs.sh: make the local certificate authority (CA) and the TLS
# certificates for the home-iot-yocto MQTT broker and its clients.
#
# Usage (on the Mac, from any folder):
#   bash pki/make-certs.sh
#
# The script makes these files in pki/:
#   ca.key / ca.crt                   The CA. ca.key never leaves the Mac.
#   server.key / server.crt           mosquitto on Pi2 (port 8883).
#   esp32-sensor-node.key / .crt      The ESP32 client.
#   test-client.key / .crt            mosquitto_pub / mosquitto_sub tests from the Mac.
#
# All keys are EC P-256. EC keys are small and fast on the ESP32.
# The script does not overwrite the CA. If you delete ca.key, all old
# certificates become useless, so the script stops instead.
# The script makes a certificate only if it does not exist yet.
# To make a new certificate, delete its .crt and .key, then run the script again.
#
# Then the script copies the files to the builds that use them:
#   Pi2 image:  pi-yocto/meta-home-iot/recipes-connectivity/mosquitto/files/
#   ESP32:      esp32-sensor-node/certs/
#
# git keeps the public .crt files. .gitignore excludes all .key files.
# A fresh clone has no keys: run this script before the first build.

set -euo pipefail

PKI_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(dirname "$PKI_DIR")"
MOSQ_FILES="$REPO_DIR/pi-yocto/meta-home-iot/recipes-connectivity/mosquitto/files"
ESP32_CERTS="$REPO_DIR/esp32-sensor-node/certs"

# The DHCP reservation in the router gives Pi2 this address.
SERVER_IP="10.0.0.65"
SERVER_DNS="raspberrypi2.local"

CA_DAYS=3650
LEAF_DAYS=730

cd "$PKI_DIR"
umask 077

new_key() {
    openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "$1"
}

# Step 1: the CA.
if [ -f ca.key ] || [ -f ca.crt ]; then
    if [ ! -f ca.key ] || [ ! -f ca.crt ]; then
        echo "error: only one of ca.key and ca.crt exists. Fix this by hand." >&2
        exit 1
    fi
    echo "CA exists, kept: ca.crt"
else
    new_key ca.key
    openssl req -x509 -new -key ca.key -sha256 -days "$CA_DAYS" \
        -subj "/O=home-iot-yocto/CN=home-iot-yocto local CA" \
        -addext "basicConstraints=critical,CA:TRUE,pathlen:0" \
        -addext "keyUsage=critical,keyCertSign,cRLSign" \
        -out ca.crt
    echo "CA made: ca.crt"
fi

# Make one leaf certificate, signed by the CA.
#   $1 = file name without extension
#   $2 = common name (CN). mosquitto uses it as the user name.
#   $3 = extended key usage: serverAuth or clientAuth
#   $4 = subjectAltName value, or empty
make_leaf() {
    local name="$1" cn="$2" eku="$3" san="$4"
    if [ -f "$name.crt" ] && [ -f "$name.key" ]; then
        echo "certificate exists, kept: $name.crt"
        return
    fi
    local ext
    ext="$(mktemp)"
    {
        echo "basicConstraints=critical,CA:FALSE"
        echo "keyUsage=critical,digitalSignature"
        echo "extendedKeyUsage=$eku"
        if [ -n "$san" ]; then
            echo "subjectAltName=$san"
        fi
    } > "$ext"
    new_key "$name.key"
    openssl req -new -key "$name.key" -subj "/O=home-iot-yocto/CN=$cn" -out "$name.csr"
    openssl x509 -req -in "$name.csr" -CA ca.crt -CAkey ca.key -CAcreateserial \
        -sha256 -days "$LEAF_DAYS" -extfile "$ext" -out "$name.crt"
    rm -f "$name.csr" "$ext"
    echo "certificate made: $name.crt"
}

# Step 2: the leaf certificates.
make_leaf server            pi2-mosquitto     serverAuth "IP:$SERVER_IP,DNS:$SERVER_DNS"
make_leaf esp32-sensor-node esp32-sensor-node clientAuth ""
make_leaf test-client       test-client       clientAuth ""

# Step 3: check each certificate against the CA.
openssl verify -CAfile ca.crt server.crt esp32-sensor-node.crt test-client.crt

# Step 4: copy the files to the builds that use them.
# The public files get mode 0644. The keys keep mode 0600.
mkdir -p "$MOSQ_FILES" "$ESP32_CERTS"
install -m 0644 ca.crt server.crt "$MOSQ_FILES/"
install -m 0600 server.key "$MOSQ_FILES/"
install -m 0644 ca.crt esp32-sensor-node.crt "$ESP32_CERTS/"
install -m 0600 esp32-sensor-node.key "$ESP32_CERTS/"
echo "copied to $MOSQ_FILES and $ESP32_CERTS"

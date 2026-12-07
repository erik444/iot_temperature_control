# pki: the local certificate authority

This folder holds the certificate authority (CA) of the project and the script that makes all TLS certificates.
The MQTT broker on Pi2 uses mutual TLS on port 8883 (Phase 4).

## Before the first build

A fresh clone has no private keys, because `.gitignore` excludes all `*.key` files.
Run the script one time before you build the Pi2 image or the ESP32 firmware:

```sh
bash pki/make-certs.sh
```

The script makes the CA and the certificates in this folder.
Then it copies the files that each build needs:

| File | Copied to | Used by |
|---|---|---|
| `ca.crt`, `server.crt`, `server.key` | `pi-yocto/meta-home-iot/recipes-connectivity/mosquitto/files/` | mosquitto on Pi2 |
| `ca.crt`, `esp32-sensor-node.crt`, `esp32-sensor-node.key` | `esp32-sensor-node/certs/` | ESP32 firmware |
| `test-client.crt`, `test-client.key` | stays here | `mosquitto_sub` / `mosquitto_pub` on the Mac |

## Rules

- `ca.key` never leaves the Mac. Do not copy it to a device.
- The script does not overwrite an existing CA.
- The server certificate holds the Pi2 IP address `10.0.0.65`. If the address changes, the TLS host name check fails.
  Then change `SERVER_IP` in the script, delete `server.crt` and `server.key`, and run the script again.
- The broker reads the client certificate CN as the MQTT user name. The broker ACL (`acl` in the mosquitto files) sets the topics for each user name.

## Test from the Mac

```sh
mosquitto_sub -h 10.0.0.65 -p 8883 --cafile pki/ca.crt \
    --cert pki/test-client.crt --key pki/test-client.key -t '#' -v
```

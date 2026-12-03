SUMMARY = "Character-device driver for Pi2's onboard BMP280/BME280 sensor (/dev/pi-sensor)"
DESCRIPTION = "Out-of-tree i2c_driver exposing Pi2's own BMP280/BME280 as a \
misc char device, matching the register map and probe-both-chip-IDs \
approach already used by the ESP32 side's temperature_sensor.c. Bound to \
the sensor via the pi-sensor-overlay device tree overlay (meta-home-iot's \
linux-raspberrypi-v7 bbappend), not a hardcoded i2c-board-info entry, so \
no in-tree kernel source is ever touched."
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6"

inherit module

SRC_URI = "file://pi-sensor.c \
           file://Makefile \
          "

# This bitbake release lands file:// SRC_URI fetches under
# ${WORKDIR}/sources (= ${UNPACKDIR}), not ${WORKDIR} directly -- the same
# quirk already found and fixed for meta-home-iot's dropbear bbappend in
# Phase 2. module.bbclass doesn't set S itself, so this must be explicit.
S = "${UNPACKDIR}"

RPROVIDES:${PN} += "kernel-module-pi-sensor"

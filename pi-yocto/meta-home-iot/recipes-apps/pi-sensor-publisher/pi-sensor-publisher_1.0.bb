SUMMARY = "Publish Pi2's /dev/pi-sensor temperature over MQTT"
DESCRIPTION = "A small C daemon. It reads /dev/pi-sensor one time each \
second and publishes the value as JSON to the local mosquitto broker. \
The topic and payload use the same format as the ESP32 node."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://pi-sensor-publisher.c \
           file://pi-sensor-publisher.init \
          "

# This bitbake release puts file:// fetches in ${UNPACKDIR}, not ${WORKDIR}.
S = "${UNPACKDIR}"

# The mosquitto recipe also gives libmosquitto and its headers.
DEPENDS = "mosquitto"

# update-rc.d adds the start link. mosquitto starts at S30, so this starts at S40.
inherit update-rc.d
INITSCRIPT_NAME = "pi-sensor-publisher"
INITSCRIPT_PARAMS = "defaults 40 60"

# The program needs the sensor device at run time.
RDEPENDS:${PN} = "pi-sensor-module"

do_compile() {
    ${CC} ${CFLAGS} ${LDFLAGS} -Wall -Wextra -o pi-sensor-publisher \
        ${S}/pi-sensor-publisher.c -lmosquitto
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 pi-sensor-publisher ${D}${bindir}/pi-sensor-publisher

    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${S}/pi-sensor-publisher.init ${D}${sysconfdir}/init.d/pi-sensor-publisher
}

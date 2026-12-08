SUMMARY = "Web dashboard for the home-iot sensors"
DESCRIPTION = "A Starlette backend that receives the MQTT sensor readings, \
stores them in SQLite and serves a REST API, a live WebSocket and the \
React dashboard. It runs as user homeiot on port 8080."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

# files/app is a copy that webapp/sync-to-layer.sh makes on the Mac.
SRC_URI = "file://app \
           file://home-iot-web.init \
          "

# This bitbake release puts file:// fetches in ${UNPACKDIR}, not ${WORKDIR}.
S = "${UNPACKDIR}"

# update-rc.d: mosquitto starts at S30 and the publisher at S40, so this starts at S50.
# useradd: a system user, so the backend does not run as root.
inherit update-rc.d useradd
INITSCRIPT_NAME = "home-iot-web"
INITSCRIPT_PARAMS = "defaults 50 50"
USERADD_PACKAGES = "${PN}"
USERADD_PARAM:${PN} = "--system --no-create-home --home-dir /var/lib/home-iot-web \
                       --shell /bin/false --user-group homeiot"

# Python packages. The library recipes do not list all standard-library
# parts that they import, so this list adds them. An import test in the
# image root file system (ARM emulation in Docker) found python3-shell:
# starlette imports shlex.
RDEPENDS:${PN} = "python3-core python3-asyncio python3-json python3-logging python3-sqlite3 \
                  python3-netclient python3-crypt python3-email python3-io python3-datetime \
                  python3-math python3-threading python3-numbers python3-html python3-shell \
                  python3-starlette python3-uvicorn python3-paho-mqtt"

do_install() {
    install -d ${D}${libdir}/home-iot-web/static
    install -m 0644 ${S}/app/*.py ${S}/app/schema.sql ${D}${libdir}/home-iot-web/
    cp -R --no-preserve=ownership ${S}/app/static/. ${D}${libdir}/home-iot-web/static/
    find ${D}${libdir}/home-iot-web -type d -exec chmod 0755 {} +
    find ${D}${libdir}/home-iot-web -type f -exec chmod 0644 {} +

    # The database folder. Only homeiot can read it.
    install -d -m 0750 -o homeiot -g homeiot ${D}${localstatedir}/lib/home-iot-web

    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${S}/home-iot-web.init ${D}${sysconfdir}/init.d/home-iot-web
}

FILES:${PN} = "${libdir}/home-iot-web ${localstatedir}/lib/home-iot-web ${sysconfdir}/init.d"

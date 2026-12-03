FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI += "file://mosquitto.conf"

# Phase 3: replace mosquitto's own built-in default config (which only
# binds localhost with no listener suitable for the ESP32 to reach) with
# this project's plaintext pipeline-validation config. See
# files/mosquitto.conf for why this is deliberately insecure for now
# (Phase 4 adds mutual TLS).
#
# Also create the persistence directory. First attempt assumed mosquitto
# runs as root (reasoned from files/mosquitto.init execing via
# start-stop-daemon with no --chuid flag) and left the directory
# root:root -- wrong, confirmed on real hardware: mosquitto drops its own
# privileges internally and actually runs as uid 999 (the "mosquitto"
# system user this same recipe creates via `inherit useradd`), so a
# root:root 0755 directory is not writable by it. Not caught at build
# time since mosquitto starts and opens its listen socket successfully
# either way -- the broker only touches this directory for persistence
# writes, not at startup.
#
# Fixed via pkg_postinst rather than chowning at do_install time: at
# do_install, this recipe's own useradd hasn't run yet (useradd happens
# via a pkg_preinst scriptlet executed during image rootfs construction,
# not during this recipe's isolated build), so the "mosquitto" user/group
# wouldn't exist yet for `install -o/-g` to resolve. pkg_preinst (useradd,
# from the inherited class) is guaranteed to run before this same
# package's own pkg_postinst, so the user reliably exists by the time
# this runs.
do_install:append() {
    install -m 0644 ${UNPACKDIR}/mosquitto.conf ${D}${sysconfdir}/mosquitto/mosquitto.conf

    install -d -m 0755 ${D}${localstatedir}/lib/mosquitto
}

FILES:${PN} += "${localstatedir}/lib/mosquitto"

pkg_postinst:${PN}() {
    chown mosquitto:mosquitto $D${localstatedir}/lib/mosquitto
}

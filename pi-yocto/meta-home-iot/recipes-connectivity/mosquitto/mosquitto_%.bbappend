FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

# mosquitto.conf and acl are in git.
# ca.crt and server.crt are public, and are in git.
# server.key is private. .gitignore excludes it. pki/make-certs.sh makes it
# and copies it here. Run that script before the first build.
SRC_URI += "file://mosquitto.conf \
            file://acl \
            file://ca.crt \
            file://server.crt \
            file://server.key \
           "

# Replace the upstream default configuration with our configuration.
# See files/mosquitto.conf for the two listeners (Phase 4: mutual TLS).
#
# The persistence directory, the acl file and the private key must belong
# to the "mosquitto" user or group. mosquitto 2.x warns about an acl file
# that other users can read, or that another user owns, and says that
# later versions refuse to load it. Thus acl gets mode 0640, owner mosquitto. mosquitto drops its root privileges and runs
# as that user (uid 999 on the device). The user does not exist yet at
# do_install time: the useradd class adds it in pkg_preinst, during image
# construction. pkg_preinst always runs before pkg_postinst of the same
# package, so pkg_postinst sets the owners.
do_install:append() {
    install -m 0644 ${UNPACKDIR}/mosquitto.conf ${D}${sysconfdir}/mosquitto/mosquitto.conf
    install -m 0640 ${UNPACKDIR}/acl ${D}${sysconfdir}/mosquitto/acl

    install -d -m 0755 ${D}${sysconfdir}/mosquitto/certs
    install -m 0644 ${UNPACKDIR}/ca.crt ${D}${sysconfdir}/mosquitto/certs/ca.crt
    install -m 0644 ${UNPACKDIR}/server.crt ${D}${sysconfdir}/mosquitto/certs/server.crt
    install -m 0640 ${UNPACKDIR}/server.key ${D}${sysconfdir}/mosquitto/certs/server.key

    install -d -m 0755 ${D}${localstatedir}/lib/mosquitto
}

FILES:${PN} += "${localstatedir}/lib/mosquitto"

# Keep local changes to these files when the package is upgraded.
CONFFILES:${PN} += "${sysconfdir}/mosquitto/acl \
                    ${sysconfdir}/mosquitto/certs/ca.crt \
                    ${sysconfdir}/mosquitto/certs/server.crt \
                    ${sysconfdir}/mosquitto/certs/server.key \
                   "

pkg_postinst:${PN}() {
    chown mosquitto:mosquitto $D${localstatedir}/lib/mosquitto
    chown mosquitto:mosquitto $D${sysconfdir}/mosquitto/acl
    chgrp mosquitto $D${sysconfdir}/mosquitto/certs/server.key
}

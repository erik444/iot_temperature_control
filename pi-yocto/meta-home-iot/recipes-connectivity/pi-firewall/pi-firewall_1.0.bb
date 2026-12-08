SUMMARY = "nftables packet filter rules for Pi2"
DESCRIPTION = "Installs the nftables rules and a SysV init script that \
loads them at boot. Incoming traffic is dropped, except SSH and MQTT TLS \
from the LAN, ping, DHCP renewal and replies. Port 80 from the \
LAN is redirected to the dashboard on 8080. IPv6 is link-local only."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://nftables.conf \
           file://pi-firewall.init \
           file://ipv6-modprobe.conf \
           file://ipv6-load.conf \
          "

# This bitbake release puts file:// fetches in ${UNPACKDIR}, not ${WORKDIR}.
S = "${UNPACKDIR}"

# Start in rcS at S40, before all network daemons in rc5.
inherit update-rc.d
INITSCRIPT_NAME = "pi-firewall"
INITSCRIPT_PARAMS = "start 40 S ."

# The kernel has nftables only as modules. The image installs no module
# that no package asks for, so this list names each module the rules use.
# nft loads them on demand through modprobe.
RDEPENDS:${PN} = "nftables \
    kernel-module-nf-tables \
    kernel-module-nfnetlink \
    kernel-module-nf-conntrack \
    kernel-module-nft-ct \
    kernel-module-nft-limit \
    kernel-module-nft-log \
    kernel-module-nf-log-syslog \
    kernel-module-nft-chain-nat \
    kernel-module-nft-redir \
    kernel-module-nf-nat \
    kernel-module-ipv6 \
"

do_install() {
    install -d ${D}${sysconfdir}/init.d
    install -m 0644 ${S}/nftables.conf ${D}${sysconfdir}/nftables.conf
    install -m 0755 ${S}/pi-firewall.init ${D}${sysconfdir}/init.d/pi-firewall

    # IPv6, link-local only (see ipv6-modprobe.conf).
    install -d ${D}${sysconfdir}/modprobe.d ${D}${sysconfdir}/modules-load.d
    install -m 0644 ${S}/ipv6-modprobe.conf ${D}${sysconfdir}/modprobe.d/ipv6.conf
    install -m 0644 ${S}/ipv6-load.conf ${D}${sysconfdir}/modules-load.d/ipv6.conf
}

CONFFILES:${PN} = "${sysconfdir}/nftables.conf"

# Phase 3: Pi2's own BMP280/BME280 sensor, bound via a device tree overlay
# rather than a hardcoded i2c-board-info entry -- see
# files/pi-sensor-overlay.dts for why (custom compatible string, so this
# project's own pi-sensor-module driver claims the device, not any
# in-tree IIO driver).
#
# kernel-devicetree.bbclass's do_compile:append runs `oe_runmake
# overlays/pi-sensor.dtbo` directly against the kernel source tree
# (confirmed by reading the class itself, not assumed) -- so the overlay's
# .dts source has to actually exist inside ${S}/arch/arm/boot/dts/overlays/
# before do_compile runs, matching where the kernel's own
# %.dtbo: %-overlay.dts rule (scripts/Makefile.dtbs) expects to find it.
# This bitbake release lands plain file:// SRC_URI entries under
# ${UNPACKDIR}, not ${S} -- same quirk already found for the dropbear
# bbappend in Phase 2 -- so the file needs an explicit copy step rather
# than relying on SRC_URI alone to place it correctly.
#
# This bbappend only makes the overlay buildable. Whether it's actually
# added to KERNEL_DEVICETREE (and whether config.txt loads it + enables
# the i2c1 bus) is a local.conf/build.sh decision -- RPI_KERNEL_DEVICETREE_
# OVERLAYS and ENABLE_I2C/RPI_EXTRA_CONFIG -- matching how mosquitto's
# recipe just provides the package while IMAGE_INSTALL in local.conf
# decides to install it.
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI += "file://pi-sensor-overlay.dts"

do_configure:append() {
    cp ${UNPACKDIR}/pi-sensor-overlay.dts ${S}/arch/${ARCH}/boot/dts/overlays/
}

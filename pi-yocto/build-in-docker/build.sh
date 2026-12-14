#!/usr/bin/env bash
set -euo pipefail

# Drives a Yocto 6.0 "wrynose" build for Pi2 (MACHINE raspberrypi2), run
# inside the Dockerfile in this directory. As of wrynose, the traditional
# "git clone poky" combo-layer workflow is deprecated in favor of the
# bitbake-setup tool + a layer/machine "fragment" system. This script was
# validated step-by-step against a real run, not written from docs alone --
# see the comments below for specifics that differed from the official
# Quick Build guide.
#
# Usage (from the Mac):
#   docker build -t home-iot-yocto-builder build-in-docker/
#   docker volume create home-iot-yocto-tmp   # one-time; case-sensitive TMPDIR, see below
#   docker run -it --rm \
#     -v "$(pwd)/build:/home/builder/build" \
#     -v home-iot-yocto-tmp:/home/builder/yocto-tmp \
#     -v "$(pwd)/build-in-docker:/home/builder/build-in-docker:ro" \
#     -v "$(pwd)/meta-home-iot:/home/builder/build/bitbake-builds/poky-wrynose/layers/meta-home-iot:ro" \
#     home-iot-yocto-builder bash /home/builder/build-in-docker/build.sh
#
# The meta-home-iot mount is this project's own layer (pi-yocto/meta-home-iot
# in the repo) -- holds project-specific recipes/bbappends that don't belong
# hand-patched into vendored layers like meta-raspberrypi/openembedded-core.
#
# IMPORTANT: `source .../init-build-env` (below) changes the shell's cwd to
# the build directory as a side effect. Every path used after that point is
# captured as an absolute path *before* sourcing, specifically to avoid a
# real bug hit during validation: a relative path written after sourcing
# silently resolved against the new (post-source) cwd instead of the
# original one, cloning meta-raspberrypi into a wrongly-nested directory.

WORKDIR="${WORKDIR:-/home/builder/build}"
MACHINE_FRAGMENT="machine/raspberrypi2"
IMAGE="core-image-minimal"

mkdir -p "$WORKDIR"
cd "$WORKDIR"

# Step 1: initialize the build config. meta-raspberrypi isn't a core layer,
# so it can't be selected as the MACHINE at init time -- init with a
# placeholder (qemux86-64, from the Quick Build guide's own example) and
# swap to the real target once the layer is added below.
# Confirmed by a real run: bitbake-setup nests the setup under
# "bitbake-builds/<config-name>/", not "<config-name>/" directly -- not
# documented, found by inspecting the actual init output.
SETUP_DIR="$WORKDIR/bitbake-builds/poky-wrynose"
if [ ! -d "$SETUP_DIR" ]; then
    bitbake-setup init --non-interactive poky-wrynose poky distro/poky machine/qemux86-64
fi

LAYERS_DIR="$SETUP_DIR/layers"
BUILD_DIR="$SETUP_DIR/build"

# Step 2: add meta-raspberrypi (wrynose branch -- must match the release
# branch above, or layer compatibility checks will fail). Confirmed on a
# real clone: raspberrypi2.conf exists on this branch's conf/machine/.
if [ ! -d "$LAYERS_DIR/meta-raspberrypi" ]; then
    git clone -b wrynose https://git.yoctoproject.org/meta-raspberrypi "$LAYERS_DIR/meta-raspberrypi"
fi

# Patch the boot partition in meta-raspberrypi's own wks file. Two real
# issues were found here, not guessed -- found by reading real BPB bytes
# off the built image after Pi2's firmware loaded bootcode.bin (one brief
# green LED blink) and then hung, producing zero serial output no matter
# how the UART side was configured or wired:
#
# 1. The default partition (--size 100, ~126-136MB actual) produces a FAT
#    filesystem with ~32,000 4KB clusters -- below the 65,525-cluster
#    threshold the FAT spec itself uses to decide FAT16 vs FAT32, so
#    mkfs.fat silently built genuine FAT16 inside a partition whose MBR
#    entry is still typed 0x0c ("FAT32, LBA"). Growing the partition to
#    --size 300 alone did NOT fix this: mkdosfs auto-scales cluster size
#    upward as partition size grows (its own FAT16-era sizing table), so
#    cluster *count* stayed roughly flat (~49,890 at 300MB) and never
#    actually crossed into FAT32 range.
# 2. The real fix is forcing the filesystem type directly:
#    --mkfs-extraopts="-F 32" (confirmed against wic's actual source,
#    wic/partition.py's _mkdosfs_extraopts(), which passes this straight
#    through to the underlying `mkdosfs` call) makes mkdosfs build genuine
#    FAT32 structure regardless of its own size-based cluster heuristics.
#    --size 300 is kept anyway as comfortable headroom (mkdosfs can warn on
#    forced FAT32 at very small sizes; 300MB has no such issue).
#
# This edits the vendored layer file directly rather than overriding
# WKS_FILE from a separate layer, since meta-home-iot isn't registered as
# an actual bitbake layer yet -- revisit if/when it is.
WKS_FILE="$LAYERS_DIR/meta-raspberrypi/files/wic/sdimage-raspberrypi.wks"
# GNU sed syntax -- this script only ever runs inside the Ubuntu container,
# never directly on the macOS host.
if [ -f "$WKS_FILE" ] && ! grep -q -- 'mkfs-extraopts' "$WKS_FILE"; then
    sed -i 's/--size 100/--size 300 --mkfs-extraopts="-F 32"/' "$WKS_FILE"
fi

# Source AFTER the clone above, using only absolute paths from here on --
# this changes cwd to $BUILD_DIR as a side effect. Relaxed `set -u` around
# this specific call: oe-init-build-env references $BBSERVER without a
# default, which is fine under normal (non-nounset) bash but is a hard
# error under `set -u` -- hit this for real on the first full run. The
# script isn't written to be nounset-safe; that's expected for a
# third-party vendor script, not something to "fix" upstream.
set +u
source "$BUILD_DIR/init-build-env"
set -u

# Stale bitbake.sock/hashserve.sock/bitbake.lock left behind by a container
# that exited (e.g. via --rm) without the bitbake server shutting down
# cleanly will break the next run with "OSError: [Errno 95] Operation not
# supported" when it tries to rebind the socket -- hit this for real during
# validation. Harmless to clear at the start of every run since these are
# recreated fresh each time anyway.
rm -f "$BUILD_DIR"/bitbake.sock "$BUILD_DIR"/hashserve.sock "$BUILD_DIR"/bitbake.lock

bitbake-layers show-layers | grep -q meta-raspberrypi || bitbake-layers add-layer "$LAYERS_DIR/meta-raspberrypi"

# Step 2b: add meta-openembedded (wrynose branch) for the mosquitto
# recipe -- meta-networking (which owns recipes-connectivity/mosquitto)
# itself depends on meta-oe ("openembedded-layer", for mosquitto's own
# DEPENDS: cjson, uthash) and meta-python, both confirmed via a real
# clone's conf/layer.conf rather than assumed. All three are sub-layers
# of the same meta-openembedded repo, so one clone covers all of them.
if [ ! -d "$LAYERS_DIR/meta-openembedded" ]; then
    git clone -b wrynose https://git.openembedded.org/meta-openembedded "$LAYERS_DIR/meta-openembedded"
fi
bitbake-layers show-layers | grep -q 'openembedded-layer' || bitbake-layers add-layer "$LAYERS_DIR/meta-openembedded/meta-oe"
bitbake-layers show-layers | grep -q 'meta-python' || bitbake-layers add-layer "$LAYERS_DIR/meta-openembedded/meta-python"
bitbake-layers show-layers | grep -q 'networking-layer' || bitbake-layers add-layer "$LAYERS_DIR/meta-openembedded/meta-networking"

# Step 2c: add this project's own meta-home-iot layer, mounted into the
# container at $LAYERS_DIR/meta-home-iot (see the docker run invocation in
# the usage comment above). Holds project-specific recipes/bbappends --
# e.g. the dropbear root-login fix and the mosquitto config below -- that
# don't belong hand-patched into vendored layers.
if [ -d "$LAYERS_DIR/meta-home-iot" ]; then
    bitbake-layers show-layers | grep -q 'home-iot' || bitbake-layers add-layer "$LAYERS_DIR/meta-home-iot"
fi

# Step 3: switch the target machine to Pi2.
bitbake-config-build enable-fragment "$MACHINE_FRAGMENT"

# Step 4: buildhistory on from day one, per the project plan (Track 1 §6
# performance/footprint baseline) -- appended idempotently.
if ! grep -q 'INHERIT += "buildhistory"' conf/local.conf 2>/dev/null; then
    {
        echo 'INHERIT += "buildhistory"'
        echo 'BUILDHISTORY_COMMIT = "1"'
    } >> conf/local.conf
fi

# Step 4b: redirect TMPDIR onto a Docker-managed named volume (mounted at
# /home/builder/yocto-tmp by the `docker run` invocation, not this script).
# Hit for real on the first full run: macOS's default APFS is
# case-insensitive, and bitbake's own sanity checker hard-fails if TMPDIR is
# on a case-insensitive filesystem -- a host bind-mount of the Mac's own
# disk doesn't work for this one directory. Named volumes live inside
# Docker Desktop's Linux VM instead, which is case-sensitive. Everything
# else (layers, conf, downloads, sstate-cache) stays on the host bind-mount
# for easy inspection from the Mac side; only TMPDIR needs this. One real
# consequence: buildhistory output (under TMPDIR by default) isn't a plain
# folder on the Mac anymore -- inspect it via `docker run` + the volume, or
# `docker cp`, when the Phase 6 performance/footprint pass needs it.
if ! grep -q '^TMPDIR' conf/local.conf 2>/dev/null; then
    echo 'TMPDIR = "/home/builder/yocto-tmp"' >> conf/local.conf
fi

# Step 4c: headless target -- no display, no GUI. Pi2's job in this project
# is a mosquitto broker + a kernel module + (later) a FastAPI service; it
# never drives a screen. meta-raspberrypi defaults MACHINE_FEATURES to
# include "vc4graphics", which sets mesa as the provider for virtual/libgl
# et al, and mesa in turn drags in a full native LLVM build. That LLVM
# compile is what OOM-killed the first real build attempt (exit 137) -- and
# it was never wanted in the first place: it costs hours of build time and
# GBs of disk for a box with no display. Dropping it serves this project's
# own "minimal image on a constrained target" goal (Track 1 Section 6
# footprint analysis) rather than just dodging the crash.
if ! grep -q '^DISABLE_VC4GRAPHICS' conf/local.conf 2>/dev/null; then
    {
        echo 'DISTRO_FEATURES:remove = "opengl vulkan"'
        echo 'DISABLE_VC4GRAPHICS = "1"'
    } >> conf/local.conf
fi

# Step 4d: cap parallelism. Docker Desktop on this Mac is allocated ~7.6GB,
# and bitbake otherwise scales to the 8 visible CPUs -- enough concurrent
# compiler processes to exhaust that. Belt-and-braces alongside 4c.
# Lowered from 4 to 2 after a real OOM during Phase 3: adding
# meta-openembedded's layers (for mosquitto) makes many more recipes
# simultaneously buildable, and do_rootfs's normal package-feed/opkg-index
# requirements (NOT a functional DEPENDS -- confirmed via task-depends.dot)
# pull a full target-architecture cmake compile into the graph. cmake is
# itself a heavy C++ codebase; 4 concurrent bitbake tasks each running
# their own -j4 compile could stack multiple such heavy builds
# simultaneously and exhaust available memory with no compiler error text
# (silent OOM-kill, same signature as the earlier LLVM/mesa issue).
if ! grep -q '^BB_NUMBER_THREADS' conf/local.conf 2>/dev/null; then
    {
        echo 'BB_NUMBER_THREADS = "2"'
        echo 'PARALLEL_MAKE = "-j 2"'
    } >> conf/local.conf
fi

# Step 4e: enable the serial console (GPIO UART pins 8/10). Off by default
# in meta-raspberrypi -- confirmed by reading rpi-cmdline.bb: CMDLINE_SERIAL
# (the piece that adds "console=serial0,115200" to cmdline.txt) is only
# populated when ENABLE_UART is explicitly "1". Without this, the kernel
# never sends anything out the UART at all -- found this for real while
# trying to read Pi2's boot console over a USB-serial adapter and getting
# zero bytes even across a full power-cycle; wiring and the adapter driver
# were both fine, the image simply never wrote to the port. Needed for the
# plan's own "boots over serial" verification step, and generally useful on
# a board with no display.
if ! grep -q '^ENABLE_UART' conf/local.conf 2>/dev/null; then
    echo 'ENABLE_UART = "1"' >> conf/local.conf
fi

# Step 4f: add an SSH server (dropbear -- the conventional lightweight
# choice for minimal Yocto images). Added after the UART serial console
# proved too unreliable to use for boot verification. Root login and the
# actual authentication method (the project's existing pi2_home_iot SSH
# public key, installed as a real file, not a password) are both handled
# in meta-home-iot/recipes-core/dropbear/dropbear_%.bbappend (see Step 2b
# above) -- not here. A password-hash-based approach (EXTRA_USERS_PARAMS
# usermod -p <hash>) was tried first and abandoned: OE's
# useradd_base.bbclass perform_usermod() runs the final usermod command
# through `eval`, which re-parses and re-expands the string a SECOND time
# -- so a crypt(3) hash's $-led segments ($6, $DfdL3j1Q1FSugWLe, ...) get
# treated as unset shell variables and expanded to empty on that second
# pass, regardless of how carefully the value was escaped/quoted for the
# first pass. Confirmed by inspecting the actual (corrupted) /etc/shadow
# entry in a built image -- every $ had been stripped. A real SSH key
# file sidesteps the whole chain of variable expansion.
if ! grep -q 'ssh-server-dropbear' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_FEATURES += "ssh-server-dropbear"' >> conf/local.conf
fi

# Step 4g2: disable SPDX/SBOM generation (on by default via poky's
# INHERIT_DISTRO). Supply-chain-compliance tooling this learning project
# has no use for -- cuts ~900 unneeded tasks (confirmed: 4680 -> 3766 in a
# dry run after disabling), which is a real, worthwhile reduction in
# build time/resource use on its own, independent of the cmake OOM
# investigated alongside it in Step 4d above.
if ! grep -q 'INHERIT:remove = "create-spdx"' conf/local.conf 2>/dev/null; then
    echo 'INHERIT:remove = "create-spdx"' >> conf/local.conf
fi

# Step 4h: install mosquitto (Phase 3). Config (plaintext/anonymous
# listener for pipeline validation -- Phase 4 adds mutual TLS) comes from
# meta-home-iot/recipes-connectivity/mosquitto/mosquitto_%.bbappend, not
# here; this just adds the package to the image.
if ! grep -q 'IMAGE_INSTALL:append = " mosquitto"' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " mosquitto"' >> conf/local.conf
fi

# Step 4i: Pi2's own BMP280/BME280 kernel module (Phase 3, remaining
# piece). The overlay .dts itself is made buildable by meta-home-iot's
# linux-raspberrypi-v7_%.bbappend (copies it into the kernel source's
# arch/arm/boot/dts/overlays/); these lines are what actually turn it on:
# ENABLE_I2C=1 gets rpi-config's do_deploy to emit "dtparam=i2c1=on" +
# "dtparam=i2c_arm=on" into config.txt (enables the i2c1 bus itself, same
# toggle meta-raspberrypi already exposes for this -- not something to
# reinvent via RPI_EXTRA_CONFIG); RPI_KERNEL_DEVICETREE_OVERLAYS adds the
# compiled overlays/pi-sensor.dtbo to KERNEL_DEVICETREE so it's actually
# built and deployed; RPI_EXTRA_CONFIG's dtoverlay= line is what tells the
# Pi's firmware to apply it at boot, merging the pi-sensor@76 node into
# the live device tree before Linux starts. KERNEL_MODULE_AUTOLOAD loads
# pi-sensor-module's .ko automatically at boot -- otherwise /dev/pi-sensor
# would depend on a manual `modprobe` every boot.
if ! grep -q '^ENABLE_I2C' conf/local.conf 2>/dev/null; then
    echo 'ENABLE_I2C = "1"' >> conf/local.conf
fi
if ! grep -q 'RPI_KERNEL_DEVICETREE_OVERLAYS:append' conf/local.conf 2>/dev/null; then
    echo 'RPI_KERNEL_DEVICETREE_OVERLAYS:append = " overlays/pi-sensor.dtbo"' >> conf/local.conf
fi
if ! grep -q 'dtoverlay=pi-sensor' conf/local.conf 2>/dev/null; then
    echo 'RPI_EXTRA_CONFIG:append = "dtoverlay=pi-sensor"' >> conf/local.conf
fi
if ! grep -q 'KERNEL_MODULE_AUTOLOAD' conf/local.conf 2>/dev/null; then
    echo 'KERNEL_MODULE_AUTOLOAD:append = " pi-sensor"' >> conf/local.conf
fi
if ! grep -q 'IMAGE_INSTALL:append = " pi-sensor-module"' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " pi-sensor-module"' >> conf/local.conf
fi

# Step 4j: install and load the I2C bus controller driver (2026-12-01).
# The live device tree marks i2c1 as compatible = "brcm,bcm2835-i2c".
# The i2c-bcm2835 driver handles that controller. The kernel builds this
# driver as a module, but core-image-minimal does not install it.
# Without it, no I2C adapter exists, so pi-sensor never probes.
# Symptom: pi_sensor loads, but /dev/pi-sensor does not exist.
# This image does not load modules by modalias, so autoload it by name.
# i2c-dev gives /dev/i2c-1 for debugging with i2c-tools.
if ! grep -q 'kernel-module-i2c-bcm2835' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " kernel-module-i2c-bcm2835 kernel-module-i2c-dev"' >> conf/local.conf
    echo 'KERNEL_MODULE_AUTOLOAD:append = " i2c-bcm2835 i2c-dev"' >> conf/local.conf
fi

# Step 4k: install the MQTT publisher for Pi2's own sensor (2026-12-01).
# The recipe is meta-home-iot/recipes-apps/pi-sensor-publisher/.
# Its init script starts the daemon after mosquitto (S40 after S30).
if ! grep -q 'pi-sensor-publisher' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " pi-sensor-publisher"' >> conf/local.conf
fi

# Step 4l: install the chrony time client (Phase 4, 2026-12-07).
# Pi2 has no real-time clock. Without a time client, the clock starts in
# the past at each boot. TLS checks the dates of each certificate, so the
# broker rejects valid client certificates. The recipe is in meta-networking.
# Its init script starts chronyd at S20, before mosquitto (S30).
# chronyc is a separate package. It gives "chronyc tracking" for checks.
if ! grep -q ' chrony ' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " chrony chronyc "' >> conf/local.conf
fi

# Step 4m: install the nftables packet filter (2026-12-07).
# The recipe is meta-home-iot/recipes-connectivity/pi-firewall/.
# Its init script loads /etc/nftables.conf in rcS (S40), before the daemons.
# The recipe also pulls in the nft tool and the netfilter kernel modules.
if ! grep -q 'pi-firewall' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " pi-firewall"' >> conf/local.conf
fi

# Step 4n: install the web dashboard and mDNS (Phase 5, 2026-12-07).
# The recipe is meta-home-iot/recipes-apps/home-iot-web/. Its files/app/
# folder is a copy that webapp/sync-to-layer.sh makes on the Mac, because
# this container cannot see webapp/. Stop here if the copy is missing.
APP_COPY="$LAYERS_DIR/meta-home-iot/recipes-apps/home-iot-web/files/app/app.py"
if [ ! -f "$APP_COPY" ]; then
    echo "error: $APP_COPY is missing. Run 'bash webapp/sync-to-layer.sh' on the Mac first." >&2
    exit 1
fi
# avahi-daemon publishes the name raspberrypi2.local on the LAN (mDNS).
# avahi without D-Bus: the image does not need the D-Bus daemon for this.
# The root partition was 40 MB with 13 MB free. Python, the web app and the
# database need space, so add 1 GiB (the value is in KiB).
if ! grep -q 'home-iot-web' conf/local.conf 2>/dev/null; then
    echo 'IMAGE_INSTALL:append = " home-iot-web avahi-daemon"' >> conf/local.conf
    echo 'PACKAGECONFIG:pn-avahi = ""' >> conf/local.conf
    echo 'IMAGE_ROOTFS_EXTRA_SPACE = "1048576"' >> conf/local.conf
fi
# avahi needs glib. With "ptest" in DISTRO_FEATURES, bitbake also builds the
# dependencies of glib's test package (python3-dbusmock -> pygobject -> cairo),
# even though the image does not install them. cairo then fails its QA check
# "invalid PACKAGECONFIG(s): egl", because this build removes opengl.
# Remove only that option. Removing "ptest" would rebuild every recipe.
if ! grep -q 'PACKAGECONFIG:remove:pn-cairo' conf/local.conf 2>/dev/null; then
    echo 'PACKAGECONFIG:remove:pn-cairo = "egl"' >> conf/local.conf
fi

# Step 4o: Phase 6 (performance and footprint, 2026-12-14).
# dropbear recommends xauth for X11 forwarding. This image has no X11, but
# xauth pulls in libx11 and 5 other X libraries (about 1.2 MB).
if ! grep -q 'BAD_RECOMMENDATIONS += "xauth"' conf/local.conf 2>/dev/null; then
    echo 'BAD_RECOMMENDATIONS += "xauth"' >> conf/local.conf
fi

# Step 5: build. This is a multi-hour, multi-GB first build (fetches +
# compiles the entire base Linux userspace from source) -- run it in the
# background, not inline in a foreground session.
bitbake "$IMAGE"

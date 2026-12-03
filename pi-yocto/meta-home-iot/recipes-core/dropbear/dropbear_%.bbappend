FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI += "file://authorized_keys"

# dropbear's own default /etc/default/dropbear (installed by the vendored
# openembedded-core recipe) ships DROPBEAR_EXTRA_ARGS="-w" -- dropbear's
# literal "disallow root logins" flag. Found this for real: SSH connected
# and offered a password prompt (confirming dropbear itself was running
# correctly), but every password attempt was rejected regardless of the
# password/hash being correct. Strip -w from the installed file right
# after dropbear's own do_install, rather than trying to express a shell
# function in local.conf (which only supports plain variable assignment,
# not function definitions -- confirmed by a real bitbake ParseError).
#
# Also install the project's existing pi2_home_iot SSH public key as
# root's authorized_keys, rather than relying on EXTRA_USERS_PARAMS'
# usermod -p <hash> (attempted first, in local.conf). That path failed for
# a real, confirmed reason: the resulting shadow entry came out mangled
# (every $ in the SHA-512 crypt hash was stripped). Root cause: OE's
# useradd_base.bbclass perform_usermod() runs the final usermod command
# through `eval`, which re-parses and re-expands the string a second time
# -- so a hash already unescaped once by bitbake's own $$->$ parsing gets
# every $-led segment (($6, $DfdL3j1Q1FSugWLe, ...) treated as an unset
# shell variable and expanded to empty on that second pass, regardless of
# shell quoting applied beforehand. Installing a real key file as a build
# artifact sidesteps that whole chain of variable expansion entirely, and
# is also the actually-desired long-term end state (passwordless access
# via the same key already used for Pi2's original stock-OS setup).
do_install:append() {
    sed -i 's/-w//' ${D}${sysconfdir}/default/dropbear

    install -d -m 0700 ${D}/home/root/.ssh
    # NOTE: file:// SRC_URI entries land under ${UNPACKDIR}
    # (= ${WORKDIR}/sources in this bitbake release), not ${WORKDIR}
    # directly -- confirmed in bitbake.conf after a first attempt using
    # ${WORKDIR} failed do_install with "cannot stat ... No such file or
    # directory" despite do_fetch succeeding and placing the file exactly
    # where expected.
    install -m 0600 ${UNPACKDIR}/authorized_keys ${D}/home/root/.ssh/authorized_keys
}

FILES:${PN} += "/home/root/.ssh/authorized_keys"

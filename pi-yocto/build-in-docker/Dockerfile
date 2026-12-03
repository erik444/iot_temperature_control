# Bitbake build environment for Yocto Project 6.0 "wrynose" (current LTS as
# of this writing), pinned to Ubuntu 24.04 per the Yocto Project's documented
# supported-host list. Package list is the official "headless" essential set
# from docs.yoctoproject.org/ref-manual/system-requirements.html -- not
# guessed. bitbake runs the actual build on the *Pi2 target*, this container
# only hosts the cross-build tooling on the Mac.

FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential chrpath cpio debianutils diffstat file gawk gcc git \
    iputils-ping libacl1 libcrypt-dev locales python3 python3-git \
    python3-jinja2 python3-pexpect python3-pip python3-subunit socat \
    texinfo unzip wget xz-utils zstd python3-venv ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN locale-gen en_US.UTF-8
ENV LANG=en_US.UTF-8 LANGUAGE=en_US:en LC_ALL=en_US.UTF-8

# bitbake refuses to run as root -- a dedicated non-root build user is a
# hard requirement here, not just hygiene.
RUN useradd -m -s /bin/bash builder

# Pre-create and own the TMPDIR mount point before switching users. Docker
# copies an image directory's existing contents (and ownership) into a
# *fresh, empty* named volume the first time it's mounted there -- without
# this, a freshly created volume mounts in owned by root, and the non-root
# builder user can't write to it (hit this for real: bitbake failed with
# PermissionError creating its hosttools dir).
RUN mkdir -p /home/builder/yocto-tmp && chown builder:builder /home/builder/yocto-tmp

USER builder
WORKDIR /home/builder

RUN python3 -m venv /home/builder/bitbake-setup-venv \
    && /home/builder/bitbake-setup-venv/bin/pip install --no-cache-dir bitbake-setup

ENV PATH="/home/builder/bitbake-setup-venv/bin:${PATH}"

CMD ["/bin/bash"]

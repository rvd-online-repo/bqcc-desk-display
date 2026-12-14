# x86-64 Debian build host for gamadril's hz-b500-linux (Tina SDK).
# Runs on Apple Silicon through Rosetta (OrbStack) or QEMU.
FROM --platform=linux/amd64 debian:12

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential binutils git gawk flex bison gettext patch diffutils perl file \
        wget curl rsync unzip zip bzip2 gzip xz-utils cpio tar pkg-config \
        libncurses-dev zlib1g-dev libssl-dev libelf-dev python3 python-is-python3 \
        device-tree-compiler util-linux e2fsprogs dosfstools gcc-riscv64-linux-gnu \
        cmake bc ca-certificates locales procps \
        libfreetype-dev \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -m -s /bin/bash build

# The SDK's old host tool scons 2.4.1 needs a Python 2 interpreter, which Debian 12
# no longer packages. Build 2.7.18 from python.org as "python2.7" only (altinstall),
# so plain "python" stays Python 3.
RUN cd /tmp && curl -fsSLO https://www.python.org/ftp/python/2.7.18/Python-2.7.18.tgz \
    && echo "da3080e3b488f648a3d7a4560ddee895284c3380b11d6de75edb986526b9a814  Python-2.7.18.tgz" | sha256sum -c - \
    && tar xzf Python-2.7.18.tgz && cd Python-2.7.18 \
    && ./configure --prefix=/usr/local >/dev/null && make -j"$(nproc)" >/dev/null 2>&1 && make altinstall >/dev/null \
    && cd / && rm -rf /tmp/Python-2.7.18* && python2.7 -V

# gamadril's SD image packer (hz-pack) is a small host-side Rust tool (needs Rust >= 1.88).
# Installed under /opt because /home/build is a volume that would hide it.
ENV RUSTUP_HOME=/opt/rustup CARGO_HOME=/opt/cargo PATH=/opt/cargo/bin:$PATH
RUN curl -fsSL https://sh.rustup.rs | sh -s -- -y --profile minimal --no-modify-path \
    && chown -R build:build /opt/rustup /opt/cargo && cargo --version

# hz-pack partitions the SD image with sfdisk (Debian 12 ships it in "fdisk", not util-linux).
RUN apt-get update && apt-get install -y --no-install-recommends fdisk \
    && rm -rf /var/lib/apt/lists/* && sfdisk --version

COPY build-in-container.sh /usr/local/bin/build-in-container.sh
USER build
WORKDIR /home/build
CMD ["bash", "/usr/local/bin/build-in-container.sh"]

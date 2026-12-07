# The toolchain image (bb10-cxx20): NEON by default, QNX emulated TLS, LTO.
ARG BASE=bb10-cxx20:19.1.7-6-build
FROM $BASE
# gperf: TDLib's generated sources. perl: full distribution (FindBin etc.) for OpenSSL's Configure.
# libssl-dev, zlib1g-dev: the host pass of the TDLib build. patch: for patches/openssl/.
RUN apt-get update && apt-get install -y --no-install-recommends gperf perl patch libssl-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

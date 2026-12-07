# Host test image for the UI's pure-logic units (tests/ui/run.sh builds it as tengram-uitest).
FROM debian:bookworm
RUN apt-get update && apt-get install -y --no-install-recommends g++ pkg-config qtbase5-dev qtbase5-dev-tools libqt5sql5-sqlite \
    && rm -rf /var/lib/apt/lists/*

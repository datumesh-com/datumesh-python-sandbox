FROM debian:trixie-slim@sha256:62bd423aeee912639ca8ee681c2b762cb3e25137e0a92b20be455898a9f034ad
RUN apt-get update && apt-get install -y --no-install-recommends build-essential make pkg-config zlib1g-dev libffi-dev libssl-dev \
    libbz2-dev liblzma-dev libsqlite3-dev libreadline-dev uuid-dev patch jq xz-utils ca-certificates file git time zstd \
    && rm -rf /var/lib/apt/lists/*

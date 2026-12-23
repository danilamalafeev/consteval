FROM ubuntu:24.04

RUN apt-get update && apt-get install -y --no-install-recommends \
    clang \
    llvm \
    python3 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN useradd -m -u 1000 -s /bin/bash sandbox \
    && mkdir -p /workspace \
    && chown sandbox:sandbox /workspace

WORKDIR /workspace
USER sandbox
CMD ["sleep", "infinity"]

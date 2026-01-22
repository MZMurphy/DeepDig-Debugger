FROM debian:trixie-slim

ENV DEBIAN_FRONTEND=noninteractive

# Debian Slim images exclude man pages. Remove config file so that documentation actually installs.
RUN rm -f /etc/dpkg/dpkg.cfg.d/docker

# 2. Update upstream and install needed tooling. 
RUN apt-get update && apt-get install -y \
    build-essential \
    curl \
    git \
    vim \
    nano \
    openssh-server \
    sudo \
    python3 \
    python3-pip \
    # --- !C/C++ Tools! ---
    gdb \
    valgrind \
    strace \
    ltrace \
    libc6-dbg \
    man-db \
    cmake \
    clang \
    && rm -rf /var/lib/apt/lists/*

# Reinstall core utilities to restore  man pages.
RUN apt-get update && apt-get install --reinstall -y coreutils

# Create dev user. 
RUN useradd -m -s /bin/bash dev && \
    echo "dev ALL=(ALL) NOPASSWD:ALL" >> /etc/sudoers

WORKDIR /home/dev/workspace
USER dev
CMD ["/bin/bash"]
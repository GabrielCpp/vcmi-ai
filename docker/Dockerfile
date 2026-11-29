FROM ubuntu:noble
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates cmake g++ ninja-build ccache git gdb xvfb xauth \
    libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev libsdl2-mixer-dev \
    zlib1g-dev liblzma-dev libminizip-dev libtbb-dev libsquish-dev libfmt-dev \
    libboost-dev libboost-filesystem-dev libboost-system-dev libboost-thread-dev \
    libboost-program-options-dev libboost-locale-dev libboost-iostreams-dev \
    libboost-date-time-dev libboost-atomic-dev libboost-chrono-dev \
    && rm -rf /var/lib/apt/lists/*

FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    gdb \
    libgl1-mesa-dev \
    libglm-dev \
    libsdl2-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /2fluff2die

COPY . .

RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build build

CMD ["/bin/bash"]
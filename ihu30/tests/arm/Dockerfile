FROM debian:trixie-slim AS b
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends gcc libc6-dev libglib2.0-dev pkg-config python3 python3-venv ninja-build make xz-utils ca-certificates curl bzip2 flex bison >/dev/null
RUN curl -sSL https://download.qemu.org/qemu-10.0.3.tar.xz | tar xJ -C / && mkdir /b && cd /b && /qemu-10.0.3/configure --target-list=arm-linux-user --enable-plugins --disable-system --disable-tools --disable-docs --disable-werror >/dev/null && ninja -j6 qemu-arm >/dev/null && cp qemu-arm /usr/local/bin/ && cp /qemu-10.0.3/include/qemu/qemu-plugin.h /usr/local/include/
RUN rm -rf /qemu-10.0.3 /b

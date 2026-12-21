#!/bin/sh
# Invoked from the Lab12 root with a host-created job directory.
set -eu
case "$1" in build/apps/job-*) ;; *) exit 2 ;; esac
export PATH="$(pwd)/../../tmp/lab12-toolchain/usr/bin:/usr/bin:/bin"
export TMPDIR="$(pwd)/$1"
export LC_ALL=C
ulimit -c 0
ulimit -t 10
ulimit -f 8192
ulimit -v 524288
riscv64-unknown-elf-g++ -std=c++17 -march=rv32i -mabi=ilp32 -Os -Wall -Wextra \
  -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-pic -fno-builtin \
  -ffreestanding -nostdinc -nostdinc++ -msmall-data-limit=0 -nostdlib -nostartfiles \
  -fmax-errors=2 -fdiagnostics-color=never -Dmain=app_main -include apps/sdk/io.h \
  -Wl,--no-relax,--build-id=none,-T,apps/sdk/app.ld \
  apps/sdk/crt0.S "$1/main.cpp" -lgcc -o "$1/app.elf"
riscv64-unknown-elf-objdump -d "$1/app.elf" > "$1/app.dis"

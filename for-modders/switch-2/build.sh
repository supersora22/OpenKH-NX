#!/bin/bash
# bash build.sh example.c subsdk4      Linux or WSL, with clang-18 and lld
set -e
cd "$(dirname "$0")"; O=$(mktemp -d)
clang-18 --target=aarch64-none-elf -mcpu=cortex-a57 -O2 -fPIC -ffixed-x18 -ffreestanding -fno-builtin -fvisibility=hidden -fno-stack-protector \
    -fno-asynchronous-unwind-tables -fno-strict-aliasing -fno-plt -Wall -Wextra -c "$1" -o $O/m.o
clang-18 --target=aarch64-none-elf -c crt0.s -o $O/c.o
ld.lld -shared -T module.ld -z text -z norelro -z max-page-size=4096 --hash-style=sysv --build-id=sha1 -Bsymbolic -init=moduleInit --gc-sections $O/c.o $O/m.o -o "$2.elf"
python3 mknso.py "$2.elf" "$2"

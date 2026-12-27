#!/bin/bash
# Builds the module of the Switch 2 version and puts it inside the app (source/core/module_nx2.inc).
# Needs devkitPro with libounce (https://github.com/ouncebrew/libounce) and Python 3.
set -e
cd "$(dirname "$0")"
D=${DEVKITPRO:-/opt/devkitpro}; T=$D/devkitA64/bin/aarch64-none-elf-; L=$D/libounce; O=$(mktemp -d)
${T}gcc -O2 -g -march=armv8-a -mtune=cortex-a57 -std=gnu11 -fPIC -ffixed-x18 -mgeneral-regs-only -ffreestanding -fno-builtin -fvisibility=hidden \
    -fno-stack-protector -fno-asynchronous-unwind-tables -fno-strict-aliasing -mno-outline-atomics -fno-tree-loop-distribute-patterns \
    -D__SWITCH__ -D__SWITCH2__ -Wall -Wextra -Wno-missing-field-initializers -I$L/include -c module.c -o $O/m.o
${T}gcc -c crt0.s -o $O/c.o
${T}ld -shared -T module.ld -z text -z max-page-size=4096 --hash-style=sysv --build-id=sha1 -Bsymbolic -init=moduleInit --exclude-libs=ALL --gc-sections \
    $O/c.o $O/m.o $L/lib/libounce_core.a -o $O/m.elf
python3 mknso.py $O/m.elf $O/subsdk9
python3 - $O/subsdk9 ../source/core/module_nx2.inc <<'P'
import sys
b = open(sys.argv[1], 'rb').read()
open(sys.argv[2], 'w').write('// Built from module-nx2 with its build.sh\n' + ''.join(','.join(map(str, b[i:i + 40])) + ',\n' for i in range(0, len(b), 40)))
P

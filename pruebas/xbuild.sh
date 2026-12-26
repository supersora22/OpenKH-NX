set -e
cd "$(dirname "$0")/../codigo"; D=${DKP:?pon en DKP la carpeta de devkitPro}; O=$(mktemp -d); X=$D/devkitA64/aarch64-none-elf; GI=$(aarch64-linux-gnu-gcc -print-file-name=include); V=16.1.0
F="-O2 -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -fPIE -ffunction-sections -mno-outline-atomics -fno-stack-protector -U_FORTIFY_SOURCE -U__linux__ -U__linux -Ulinux -U__gnu_linux__ -U__unix__ -U__unix -Uunix -D__SWITCH__ -D_GNU_SOURCE -nostdinc -Wall -DYAML_VERSION_MAJOR=0 -DYAML_VERSION_MINOR=2 -DYAML_VERSION_PATCH=5 -DYAML_VERSION_STRING=\"0.2.5\" -Isource/third_party/libyaml -isystem $D/libnx/include -isystem $D/portlibs/switch/include"
CPP="-isystem $X/include/c++/$V -isystem $X/include/c++/$V/aarch64-none-elf/pic -isystem $X/include/c++/$V/aarch64-none-elf"
for f in source/third_party/libyaml/*.c; do aarch64-linux-gnu-gcc $F -isystem $GI -isystem $X/include -c $f -o $O/$(basename $f .c).o; done
CI=$(python3 -c "import ziglang,os;print(os.path.dirname(ziglang.__file__))")/lib/include
for f in source/main.cpp source/core/*.cpp source/ui/*.cpp; do python3 -m ziglang clang --driver-mode=g++ --target=aarch64-none-elf -std=gnu++17 -nostdinc++ -Wno-c99-designator -Wno-unused-function ${F/-mno-outline-atomics/} $CPP -isystem $CI -isystem $X/include -c $f -o $O/$(basename $f .cpp).o; done
G=$D/devkitA64/lib/gcc/aarch64-none-elf/$V/pic; L=$X/lib/pic
aarch64-linux-gnu-ld -T $D/libnx/switch.ld -pie --no-dynamic-linker --spare-dynamic-tags=0 --gc-sections -z text -z now -z nodynamic-undefined-weak -z pack-relative-relocs --build-id=sha1 $G/crti.o $G/crtbegin.o --require-defined=main $O/*.o -L$D/portlibs/switch/lib -L$D/libnx/lib -L$L -L$G -lz -lnx -lstdc++ -lm --start-group -lgcc -lc -lsysbase -lpthread --end-group $G/crtend.o $G/crtn.o -o ${ELF:-/tmp/openkh-nx.elf}
aarch64-linux-gnu-readelf -lW ${ELF:-/tmp/openkh-nx.elf} | sed -n 1,25p
n=$(aarch64-linux-gnu-objdump -d ${ELF:-/tmp/openkh-nx.elf} | grep -c "tpidr_el0" || true); echo "accesos a tpidr_el0 en el binario: $n"

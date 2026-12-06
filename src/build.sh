#!/bin/sh
# Build WaveX for the Baofeng UV-32.  Needs: clang, lld, llvm (llvm-objcopy).
#   Debian/Ubuntu:  sudo apt install clang lld llvm
#   macOS:          brew install llvm lld   (then put $(brew --prefix llvm)/bin first in PATH)
set -e
cd "$(dirname "$0")"
CF="-DAU_EXTENDED_TX=${AU_EXTENDED_TX:-${AU_SERVICE_TX:-0}} -DAU_POCSAG_RX=${AU_POCSAG_RX:-0} -DAU_SERVICE_TX=${AU_SERVICE_TX:-0} --target=thumbv6m-none-eabi -mcpu=cortex-m0 -mthumb -Oz -ffreestanding -nostdlib -fno-builtin -fno-jump-tables -fno-unwind-tables -fno-asynchronous-unwind-tables -fomit-frame-pointer -Wall -Wextra -Werror"
clang $CF -c main.c -o main.o
clang $CF -c start.S -o start.o
ld.lld -T link.ld --gc-sections -Map=fw.map -o fw.elf start.o main.o
llvm-objcopy -O binary fw.elf wavex-uv32.bin
n=$(wc -c < wavex-uv32.bin)
echo "wavex-uv32.bin: $n bytes, $(( (n + 1023) / 1024 )) of 120 blocks"
[ "$n" -le 122880 ] || { echo "too big for the radio"; exit 1; }

#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
LIMINE_DIR="${LIMINE_DIR:-$ROOT/limine-binary}"
export LIMINE_DIR

for tool in gcc ld nm python3 sha256sum; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing build tool: $tool" >&2; exit 1; }
done
[ -x "$LIMINE_DIR/limine" ] || { echo "Limine 12.11.3 tool not found in $LIMINE_DIR" >&2; exit 1; }
"$LIMINE_DIR/limine" --version | grep -q "12.11.3" || { echo "Expected Limine 12.11.3 in $LIMINE_DIR" >&2; exit 1; }
for f in limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin BOOTX64.EFI limine-bios-hdd.h; do
    [ -f "$LIMINE_DIR/$f" ] || { echo "Limine package missing $f" >&2; exit 1; }
done
mkdir -p build
rm -f build/*.o build/kernel.elf build/W12PACK.DAT

CFLAGS=(
  -std=gnu11 -O2 -Wall -Wextra -Werror
  -Iinclude -I.
  -ffreestanding -fno-stack-protector -fno-stack-check
  -fno-pic -fno-pie -fno-asynchronous-unwind-tables
  -fno-unwind-tables -fno-common -fno-builtin
  -m64 -march=x86-64 -mno-red-zone -mno-mmx -mno-sse
  -mcmodel=kernel
)
compile() {
  local src="$1" obj="$2"
  gcc "${CFLAGS[@]}" -c "$src" -o "$obj"
}

compile kernel/main.c       build/main.o
compile kernel/pack.c       build/pack.o
compile drivers/ata_pio.c   build/ata_pio.o
compile fs/fat32.c          build/fat32.o
compile apps/exr.c          build/exr.o
compile apps/w12.c          build/w12.o
compile installer/setup.c   build/setup.o

ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 \
   --build-id=none -T linker.ld -o build/kernel.elf \
   build/main.o build/pack.o build/ata_pio.o build/fat32.o \
   build/exr.o build/w12.o build/setup.o

if nm -u build/kernel.elf | grep .; then
    echo "Kernel contains unresolved symbols." >&2
    exit 1
fi

python3 pack/make_pack.py
python3 make_iso.py
sha256sum Windows12_chatgpt_version.iso | tee Windows12_chatgpt_version.iso.sha256

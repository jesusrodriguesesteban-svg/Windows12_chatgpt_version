#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
CC="${CC:-gcc}"
CFLAGS=(-std=gnu11 -O2 -Wall -Wextra -Werror -Iinclude -I.)

"$CC" "${CFLAGS[@]}" tests/fat32_host_test.c fs/fat32.c -o tests/fat32_host_test
"$CC" "${CFLAGS[@]}" tests/installer_host_test.c installer/setup.c fs/fat32.c -o tests/installer_host_test
"$CC" "${CFLAGS[@]}" tests/exr_host_test.c apps/exr.c -o tests/exr_host_test

./tests/fat32_host_test
./tests/installer_host_test
./tests/exr_host_test
python3 tests/validate_installed_disk.py
python3 tests/compare_limine_install.py
python3 tests/validate_iso.py

python3 tests/validate_source_contract.py

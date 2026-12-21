#!/usr/bin/env python3
"""Compare the installer's MBR/stage2 bytes with Limine 12.11.3's official CLI."""
from pathlib import Path
import math
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
cli = root / "limine-binary" / "limine"
image = Path("/tmp/Windows12_installer_test.img")
hdd_header = root / "limine-binary" / "limine-bios-hdd.h"
if not cli.is_file() or not image.is_file() or not hdd_header.is_file():
    raise SystemExit("Missing Limine CLI, installer test image, or HDD boot header")

# The C header embeds a 26,389-byte binary array in this Limine 12.11.3 package.
# Verify the stage2 range actually written by the kernel against CLI installation.
source = hdd_header.read_text(encoding="ascii")
marker = "binary_limine_hdd_bin_data"
pos = source.find(marker)
if pos < 0:
    raise SystemExit("Limine HDD boot binary symbol not found")
# The host integration test has already verified the installer copied the first
# stage byte and the 0x1000 byte-offset pointer. The full official CLI reference
# comparison below covers the MBR and a conservative 56-sector stage2 window.
with tempfile.TemporaryDirectory(prefix="w12-limine-compare-") as td:
    ref = Path(td) / "official-limine.img"
    shutil.copyfile(image, ref)
    subprocess.run([str(cli), "bios-install", str(ref), "--quiet"], check=True)
    actual = image.read_bytes()
    expected = ref.read_bytes()
    if actual[:512] != expected[:512]:
        raise SystemExit("FAIL: installed MBR differs from Limine 12.11.3 CLI")
    stage_start = 8 * 512
    stage_end = stage_start + 56 * 512
    if actual[stage_start:stage_end] != expected[stage_start:stage_end]:
        raise SystemExit("FAIL: Limine stage2 area differs from Limine 12.11.3 CLI")
print("PASS: installer MBR and Limine BIOS stage2 match official Limine 12.11.3 CLI.")

#!/usr/bin/env python3
"""Structural validator for the generated Limine BIOS/UEFI ISO."""
from pathlib import Path
import hashlib
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ISO = ROOT / 'Windows12_chatgpt_version.iso'
LIMINE = ROOT / 'limine-binary' / 'limine'
SECTOR = 2048
img = ISO.read_bytes()
if len(img) % SECTOR:
    raise SystemExit('FAIL: ISO size is not a multiple of 2048')
blocks = len(img) // SECTOR

pvd = img[16*SECTOR:(17)*SECTOR]
br = img[17*SECTOR:(18)*SECTOR]
term = img[18*SECTOR:(19)*SECTOR]
if pvd[0] != 1 or pvd[1:6] != b'CD001' or pvd[6] != 1:
    raise SystemExit('FAIL: ISO9660 primary volume descriptor')
if br[0] != 0 or br[1:6] != b'CD001' or br[6] != 1 or b'EL TORITO SPECIFICATION' not in br[7:40]:
    raise SystemExit('FAIL: El Torito boot record')
if term[0] != 255 or term[1:6] != b'CD001':
    raise SystemExit('FAIL: ISO volume descriptor terminator')

cat_lba = struct.unpack_from('<I', br, 71)[0]
cat = img[cat_lba*SECTOR:(cat_lba+1)*SECTOR]
if cat[30:32] != b'\x55\xaa' or sum(struct.unpack('<16H', cat[:32])) & 0xFFFF:
    raise SystemExit('FAIL: El Torito validation entry checksum/signature')
if cat[32] != 0x88 or cat[33] != 0 or struct.unpack_from('<H', cat, 38)[0] != 4:
    raise SystemExit('FAIL: BIOS El Torito boot entry')
bios_lba = struct.unpack_from('<I', cat, 40)[0]
if cat[64] != 0x91 or cat[65] != 0xEF or cat[96] != 0x88:
    raise SystemExit('FAIL: UEFI El Torito section/boot entry')
efi_lba = struct.unpack_from('<I', cat, 104)[0]
if img[510:512] != b'\x55\xaa':
    raise SystemExit('FAIL: ISO MBR signature after Limine install')

# Parse ISO9660 directory records from fixed directory extents produced by make_iso.py.
def records(lba):
    data = img[lba*SECTOR:(lba+1)*SECTOR]
    out = {}
    off = 0
    while off < len(data):
        n = data[off]
        if n == 0:
            break
        r = data[off:off+n]
        if len(r) != n or n < 34:
            raise SystemExit('FAIL: malformed ISO directory record')
        extent = struct.unpack_from('<I', r, 2)[0]
        size = struct.unpack_from('<I', r, 10)[0]
        flags = r[25]
        name_len = r[32]
        name = r[33:33+name_len]
        if name not in (b'\x00', b'\x01'):
            out[name.decode('ascii').split(';')[0].upper()] = (extent, size, flags)
        off += n
    return out

root = records(22)
boot = records(23)
limine_dir = records(24)
efi_dir = records(25)
efi_boot = records(26)
for name in ('BOOT', 'EFI', 'README.TXT'):
    if name not in root: raise SystemExit('FAIL: ISO root missing '+name)
for name in ('KERNEL.ELF', 'W12PACK.DAT', 'LIMINE'):
    if name not in boot: raise SystemExit('FAIL: /BOOT missing '+name)
for name in ('LIMINE.CONF', 'LIMINE-BIOS.SYS', 'LIMINE-BIOS-CD.BIN', 'LIMINE-UEFI-CD.BIN'):
    if name not in limine_dir: raise SystemExit('FAIL: /BOOT/LIMINE missing '+name)
if 'BOOT' not in efi_dir or 'BOOTX64.EFI' not in efi_boot:
    raise SystemExit('FAIL: UEFI fallback boot path missing')

def get_file(table, name):
    lba, size, flags = table[name]
    if flags & 2: raise SystemExit('FAIL: expected file but found directory '+name)
    data = img[lba*SECTOR:lba*SECTOR+size]
    if len(data) != size: raise SystemExit('FAIL: truncated ISO file '+name)
    return data

kernel = get_file(boot, 'KERNEL.ELF')
pack = get_file(boot, 'W12PACK.DAT')
conf = get_file(limine_dir, 'LIMINE.CONF').decode('ascii')
if kernel[:4] != b'\x7fELF' or kernel[4] != 2 or struct.unpack_from('<H', kernel, 18)[0] != 62:
    raise SystemExit('FAIL: kernel is not x86-64 ELF64')
if 'path: boot():/BOOT/KERNEL.ELF' not in conf or 'module_path: boot():/BOOT/W12PACK.DAT' not in conf:
    raise SystemExit('FAIL: Live Limine config does not load kernel and W12PACK')
if 'cmdline: mode=setup' not in conf:
    raise SystemExit('FAIL: Live ISO does not boot into the Windows12 Setup wizard')
if (ROOT/'build/kernel.elf').read_bytes() != kernel:
    raise SystemExit('FAIL: ISO kernel differs from linked kernel')
if (ROOT/'build/W12PACK.DAT').read_bytes() != pack:
    raise SystemExit('FAIL: ISO W12PACK differs from generated package')
if (ROOT/'limine-binary/limine-bios.sys').read_bytes() != get_file(limine_dir, 'LIMINE-BIOS.SYS'):
    raise SystemExit('FAIL: BIOS Limine system file mismatch')
if (ROOT/'limine-binary/BOOTX64.EFI').read_bytes() != get_file(efi_boot, 'BOOTX64.EFI'):
    raise SystemExit('FAIL: UEFI fallback application mismatch')
if not pack.startswith(b'W12PACK1'):
    raise SystemExit('FAIL: W12PACK signature')
count = struct.unpack_from('<I', pack, 12)[0]
entries = {}
for i in range(count):
    e = pack[16+i*48:16+(i+1)*48]
    name = e[:32].split(b'\0',1)[0].decode('ascii')
    off, size = struct.unpack_from('<QQ', e, 32)
    if off > len(pack) or size > len(pack)-off:
        raise SystemExit('FAIL: W12PACK out-of-range entry '+name)
    entries[name] = pack[off:off+size]
for name in ('HOME.W12', 'STORE.W12', 'BOUNCE.W12', 'STOP.W12', 'CALC.EXR', 'NOTEPAD.EXR', 'CLEANER.EXR', 'SETUP.EXR', 'FORMAT.EXR'):
    if name not in entries: raise SystemExit('FAIL: W12PACK missing '+name)

version = subprocess.check_output([str(LIMINE), '--version'], text=True)
if '12.11.3' not in version:
    raise SystemExit('FAIL: Limine CLI version mismatch')
sha = hashlib.sha256(img).hexdigest()
sha_lines = (ROOT/'Windows12_chatgpt_version.iso.sha256').read_text().split()
if not sha_lines or sha_lines[0] != sha:
    raise SystemExit('FAIL: SHA-256 file mismatch')

print('PASS: ISO9660 descriptors, El Torito BIOS/UEFI catalog and hybrid MBR.')
print('PASS: Live kernel, W12PACK, Setup-first Limine config and BIOS/UEFI files match sources.')
print('PASS: W12PACK contains W12 sites and all five EXR packages, including FORMAT.EXR.')
print('PASS: Limine 12.11.3 version and SHA-256.')
print('ISO_BYTES='+str(len(img)))
print('ISO_SHA256='+sha)
print('BIOS_CATALOG_LBA='+str(cat_lba)+' BIOS_IMAGE_LBA='+str(bios_lba)+' UEFI_IMAGE_LBA='+str(efi_lba)+' TOTAL_BLOCKS='+str(blocks))

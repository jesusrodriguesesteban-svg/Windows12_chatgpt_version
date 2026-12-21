#!/usr/bin/env python3
"""Small deterministic ISO9660 + El Torito + GPT builder for Windows12 preview.
Uses only Python stdlib. This is intentionally limited to the files needed by this ISO.
"""
from pathlib import Path
import math, struct, uuid, zlib, shutil, subprocess, hashlib, json, os

BASE = Path(__file__).resolve().parent
LBIN = Path(os.environ.get('LIMINE_DIR', BASE.parent / 'limine-binary')).resolve()
ROOT = BASE / 'iso_root'
OUT = BASE / 'Windows12_chatgpt_version.iso'
SECTOR = 2048

def both16(n): return struct.pack('<H', n) + struct.pack('>H', n)
def both32(n): return struct.pack('<I', n) + struct.pack('>I', n)
def iso_date(): return bytes([126, 12, 21, 0, 0, 0, 0])  # 2026-12-21 UTC

def dir_record(extent, size, flags, name):
    name = bytes(name)
    nlen = len(name)
    length = 33 + nlen + (1 if nlen % 2 == 0 else 0)
    b = bytearray(length)
    b[0] = length
    b[1] = 0
    b[2:10] = both32(extent)
    b[10:18] = both32(size)
    b[18:25] = iso_date()
    b[25] = flags
    b[26] = 0
    b[27] = 0
    b[28:32] = both16(1)
    b[32] = nlen
    b[33:33+nlen] = name
    return bytes(b)

def path_entry(extent, parent, name, endian):
    name = bytes(name)
    n = len(name)
    pad = (n % 2 == 1)
    out = bytearray(8 + n + (1 if pad else 0))
    out[0] = n
    out[1] = 0
    out[2:6] = struct.pack('<I' if endian == 'L' else '>I', extent)
    out[6:8] = struct.pack('<H' if endian == 'L' else '>H', parent)
    out[8:8+n] = name
    return bytes(out)

def write_block(buf, lba, data):
    start = lba * SECTOR
    buf[start:start+len(data)] = data

def padded(data):
    return data + b'\0' * ((-len(data)) % SECTOR)

def build_catalog(bios_lba, efi_lba):
    cat = bytearray(SECTOR)
    # Validation entry: platform BIOS, ID string, checksum, key bytes.
    cat[0] = 0x01
    cat[1] = 0x00
    ident = b'EL TORITO SPECIFICATION'
    cat[4:4+len(ident)] = ident
    cat[28:30] = b'\0\0'
    cat[30:32] = b'\x55\xaa'
    total = sum(struct.unpack('<16H', cat[:32])) & 0xFFFF
    checksum = (-total) & 0xFFFF
    struct.pack_into('<H', cat, 28, checksum)
    # Initial/default BIOS boot entry.
    off = 32
    cat[off] = 0x88      # bootable
    cat[off+1] = 0x00    # no emulation
    struct.pack_into('<H', cat, off+2, 0)  # load segment
    cat[off+4] = 0       # system type
    cat[off+5] = 0
    struct.pack_into('<H', cat, off+6, 4)  # 4 x 512-byte virtual sectors
    struct.pack_into('<I', cat, off+8, bios_lba)
    # Final section header for UEFI platform.
    off = 64
    cat[off] = 0x91      # final section header
    cat[off+1] = 0xEF    # EFI platform
    struct.pack_into('<H', cat, off+2, 1)
    sid = b'UEFI BOOT IMAGE'
    cat[off+4:off+4+len(sid)] = sid
    # UEFI boot entry (no emulation, size is obtained from the image filesystem).
    off = 96
    cat[off] = 0x88
    cat[off+1] = 0x00
    struct.pack_into('<H', cat, off+2, 0)
    cat[off+4] = 0
    cat[off+5] = 0
    struct.pack_into('<H', cat, off+6, 0)
    struct.pack_into('<I', cat, off+8, efi_lba)
    return bytes(cat)

def make_gpt(total_blocks, efi_start, efi_blocks):
    # Hybrid image GPT with the EFI system partition referencing the embedded FAT image.
    entries = bytearray(128 * 128)
    esp_type = bytes.fromhex('28732ac11ff8d211ba4b00a0c93ec93b')
    unique = uuid.UUID('7a6f1b7e-12a4-4cd3-a1f0-8b12c8b2a026').bytes_le
    ent = bytearray(128)
    ent[0:16] = esp_type
    ent[16:32] = unique
    end = efi_start + efi_blocks - 1
    struct.pack_into('<QQQ', ent, 32, efi_start, end, 0)
    name = 'Windows12 EFI'.encode('utf-16le')
    ent[56:56+len(name)] = name
    entries[:128] = ent
    entries_crc = zlib.crc32(entries) & 0xFFFFFFFF

    first_usable = 10
    last_usable = total_blocks - 10
    backup_header_lba = total_blocks - 1
    backup_entries_lba = total_blocks - 9
    disk_guid = uuid.UUID('6d397fc7-e67c-4c6c-a4b8-1234567890ab').bytes_le

    def header(my_lba, alternate_lba, entries_lba):
        h = bytearray(SECTOR)
        h[0:8] = b'EFI PART'
        struct.pack_into('<I', h, 8, 0x00010000)
        struct.pack_into('<I', h, 12, 92)
        struct.pack_into('<I', h, 16, 0)
        struct.pack_into('<I', h, 20, 0)
        struct.pack_into('<QQQQ', h, 24, my_lba, alternate_lba, first_usable, last_usable)
        h[56:72] = disk_guid
        struct.pack_into('<QIII', h, 72, entries_lba, 128, 128, entries_crc)
        crc = zlib.crc32(h[:92]) & 0xFFFFFFFF
        struct.pack_into('<I', h, 16, crc)
        return bytes(h)

    return bytes(entries), header(1, backup_header_lba, 2), header(backup_header_lba, 1, backup_entries_lba), backup_entries_lba

def main():
    if ROOT.exists(): shutil.rmtree(ROOT)
    (ROOT/'BOOT'/'LIMINE').mkdir(parents=True)
    (ROOT/'EFI'/'BOOT').mkdir(parents=True)

    # Kernel is compiled by build.sh from modular source files.
    if not (BASE/'build/kernel.elf').is_file():
        raise SystemExit('build/kernel.elf missing; run build.sh first')
    if not (BASE/'build/W12PACK.DAT').is_file():
        raise SystemExit('build/W12PACK.DAT missing; run pack/make_pack.py first')

    # Keep names uppercase for plain ISO9660 compatibility.
    shutil.copy2(BASE/'build/kernel.elf', ROOT/'BOOT'/'KERNEL.ELF')
    conf = (BASE/'limine.conf').read_text(encoding='ascii')
    (ROOT/'BOOT'/'LIMINE'/'LIMINE.CONF').write_text(conf, encoding='ascii')
    for fn in ['limine-bios.sys','limine-bios-cd.bin','limine-uefi-cd.bin']:
        shutil.copy2(LBIN/fn, ROOT/'BOOT'/'LIMINE'/fn.upper())
    shutil.copy2(LBIN/'BOOTX64.EFI', ROOT/'EFI'/'BOOT'/'BOOTX64.EFI')
    (ROOT/'README.TXT').write_text(
        'Windows12_chatgpt_version - Build 08\r\n'
        'Live ISO opens the fullscreen Windows12 Setup wizard before the desktop.\r\n'
        'Try Live Mode enters the existing desktop without installing.\r\n'
        'Limine 12.11.3 x86-64; BIOS/UEFI Live ISO, BIOS/MBR installed-disk boot.\r\n'
        'Desktop includes Edgre local .W12 pages, Files, Task Manager and built-in apps.\r\n'
        'PS/2 mouse/keyboard input and double-buffered framebuffer drawing.\r\n'
        'bounce.w12 opens three windows; stop.w12 stops them.\r\n'
        'EXR1 packages are validated and dispatched to built-in apps; arbitrary native EXEs are not loaded.\r\n'
        'Installer uses bounded IDE/ATA PIO, FAT32 metadata formatting and visible progress.\r\n'
        'W12PACK.DAT is cached in RAM and copied to the installed system volume.\r\n'
        'The visual Cleaner effect is framebuffer-only and ends on restart.\r\n'
        'FORMAT.EXR clears only validated Windows12 boot markers after confirmation.\r\n', encoding='ascii')

    # Fixed ISO descriptors and directory metadata occupy sectors 16..26.
    lba_pvd, lba_bootrec, lba_term = 16, 17, 18
    lba_path_l, lba_path_m, lba_catalog = 19, 20, 21
    dirs = {
        'ROOT': 22,
        'BOOT': 23,
        'BOOT/LIMINE': 24,
        'EFI': 25,
        'EFI/BOOT': 26,
    }
    bios_cd = bytearray((ROOT/'BOOT'/'LIMINE'/'LIMINE-BIOS-CD.BIN').read_bytes())
    # Match mkisofs -boot-info-table: patch the 56-byte El Torito boot info table.
    # The BIOS image begins at LBA 27 after the fixed ISO metadata/directories.
    bios_cd_lba = 27
    struct.pack_into('<III', bios_cd, 8, 16, bios_cd_lba, len(bios_cd))
    checksum = sum(struct.unpack_from('<I', bios_cd, off)[0]
                   for off in range(64, len(bios_cd), 4)) & 0xFFFFFFFF
    struct.pack_into('<I', bios_cd, 20, checksum)
    bios_cd[24:64] = b'\0' * 40
    bios_cd = bytes(bios_cd)
    bios_sys = (ROOT/'BOOT'/'LIMINE'/'LIMINE-BIOS.SYS').read_bytes()
    efi_img = (ROOT/'BOOT'/'LIMINE'/'LIMINE-UEFI-CD.BIN').read_bytes()
    bootx64 = (ROOT/'EFI'/'BOOT'/'BOOTX64.EFI').read_bytes()
    kernel = (ROOT/'BOOT'/'KERNEL.ELF').read_bytes()
    confdata = (ROOT/'BOOT'/'LIMINE'/'LIMINE.CONF').read_bytes()
    readme = (ROOT/'README.TXT').read_bytes()
    pack_data = (BASE/'build'/'W12PACK.DAT').read_bytes()

    # Allocate every file extent dynamically. The old fixed EFI LBA (64)
    # overlapped the kernel when its file grew beyond 22 ISO blocks.
    extents = {}
    layout = [27]  # First file follows fixed ISO metadata/directories.

    def allocate(name, data):
        lba = layout[0]
        extents[name] = (lba, len(data))
        layout[0] += math.ceil(len(data) / SECTOR)
        return lba

    bios_cd_lba = allocate('LIMINE-BIOS-CD.BIN;1', bios_cd)
    allocate('LIMINE.CONF;1', confdata)
    allocate('KERNEL.ELF;1', kernel)

    # Align the EFI image to a 16 KiB boundary for tidy GPT partition placement.
    layout[0] = (layout[0] + 7) & ~7
    efi_lba = layout[0]
    efi_blocks = math.ceil(len(efi_img) / SECTOR)
    allocate('LIMINE-UEFI-CD.BIN;1', efi_img)
    allocate('LIMINE-BIOS.SYS;1', bios_sys)
    allocate('BOOTX64.EFI;1', bootx64)
    allocate('README.TXT;1', readme)
    allocate('W12PACK.DAT;1', pack_data)
    final_file_lba = layout[0]

    dirs_content = {}
    def dir_content(items):
        b = bytearray()
        for e in items: b += e
        if len(b) > SECTOR: raise RuntimeError('Directory exceeds one sector')
        return bytes(b) + b'\0'*(SECTOR-len(b))

    # Root entries.
    root_items = [dir_record(dirs['ROOT'], SECTOR, 2, b'\0'), dir_record(dirs['ROOT'], SECTOR, 2, b'\1')]
    root_items += [dir_record(dirs['BOOT'], SECTOR, 2, b'BOOT'), dir_record(dirs['EFI'], SECTOR, 2, b'EFI')]
    root_items += [dir_record(*extents['README.TXT;1'], 0, b'README.TXT;1')]
    dirs_content['ROOT'] = dir_content(root_items)

    boot_items = [dir_record(dirs['BOOT'], SECTOR, 2, b'\0'), dir_record(dirs['ROOT'], SECTOR, 2, b'\1')]
    boot_items += [dir_record(dirs['BOOT/LIMINE'], SECTOR, 2, b'LIMINE')]
    boot_items += [dir_record(*extents['KERNEL.ELF;1'], 0, b'KERNEL.ELF;1')]
    boot_items += [dir_record(*extents['W12PACK.DAT;1'], 0, b'W12PACK.DAT;1')]
    dirs_content['BOOT'] = dir_content(boot_items)

    limine_items = [dir_record(dirs['BOOT/LIMINE'], SECTOR, 2, b'\0'), dir_record(dirs['BOOT'], SECTOR, 2, b'\1')]
    limine_items += [
        dir_record(*extents['LIMINE.CONF;1'], 0, b'LIMINE.CONF;1'),
        dir_record(*extents['LIMINE-BIOS.SYS;1'], 0, b'LIMINE-BIOS.SYS;1'),
        dir_record(*extents['LIMINE-BIOS-CD.BIN;1'], 0, b'LIMINE-BIOS-CD.BIN;1'),
        dir_record(*extents['LIMINE-UEFI-CD.BIN;1'], 0, b'LIMINE-UEFI-CD.BIN;1'),
    ]
    dirs_content['BOOT/LIMINE'] = dir_content(limine_items)

    efi_items = [dir_record(dirs['EFI'], SECTOR, 2, b'\0'), dir_record(dirs['ROOT'], SECTOR, 2, b'\1')]
    efi_items += [dir_record(dirs['EFI/BOOT'], SECTOR, 2, b'BOOT')]
    dirs_content['EFI'] = dir_content(efi_items)

    eboot_items = [dir_record(dirs['EFI/BOOT'], SECTOR, 2, b'\0'), dir_record(dirs['EFI'], SECTOR, 2, b'\1')]
    eboot_items += [dir_record(*extents['BOOTX64.EFI;1'], 0, b'BOOTX64.EFI;1')]
    dirs_content['EFI/BOOT'] = dir_content(eboot_items)

    # Path tables: directory numbers 1 root, 2 BOOT, 3 BOOT/LIMINE, 4 EFI, 5 EFI/BOOT.
    p_entries_L = [
        path_entry(dirs['ROOT'], 1, b'\0', 'L'),
        path_entry(dirs['BOOT'], 1, b'BOOT', 'L'),
        path_entry(dirs['BOOT/LIMINE'], 2, b'LIMINE', 'L'),
        path_entry(dirs['EFI'], 1, b'EFI', 'L'),
        path_entry(dirs['EFI/BOOT'], 4, b'BOOT', 'L'),
    ]
    p_entries_M = [
        path_entry(dirs['ROOT'], 1, b'\0', 'M'),
        path_entry(dirs['BOOT'], 1, b'BOOT', 'M'),
        path_entry(dirs['BOOT/LIMINE'], 2, b'LIMINE', 'M'),
        path_entry(dirs['EFI'], 1, b'EFI', 'M'),
        path_entry(dirs['EFI/BOOT'], 4, b'BOOT', 'M'),
    ]
    path_l = b''.join(p_entries_L)
    path_m = b''.join(p_entries_M)

    # ISO volume descriptors.
    total_blocks = final_file_lba + 10
    if efi_lba + efi_blocks - 1 > total_blocks - 10:
        raise RuntimeError('EFI image overlaps GPT backup reserve')
    image = bytearray(total_blocks * SECTOR)

    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b'CD001'
    pvd[6] = 1
    pvd[8:40] = b'WINDOWS12 CHATGPT'.ljust(32, b' ')
    pvd[40:72] = b'W12CHATGPT'.ljust(32, b' ')
    pvd[80:88] = both32(total_blocks)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[132:140] = both32(len(path_l))
    struct.pack_into('<I', pvd, 140, lba_path_l)
    struct.pack_into('<I', pvd, 144, 0)
    struct.pack_into('>I', pvd, 148, lba_path_m)
    struct.pack_into('>I', pvd, 152, 0)
    rootrec = dir_record(dirs['ROOT'], SECTOR, 2, b'\0')
    pvd[156:156+len(rootrec)] = rootrec
    pvd[881] = 1
    write_block(image, lba_pvd, pvd)

    br = bytearray(SECTOR)
    br[0] = 0
    br[1:6] = b'CD001'
    br[6] = 1
    ident = b'EL TORITO SPECIFICATION'
    br[7:7+len(ident)] = ident
    struct.pack_into('<I', br, 71, lba_catalog)
    write_block(image, lba_bootrec, br)

    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b'CD001'
    term[6] = 1
    write_block(image, lba_term, term)

    write_block(image, lba_path_l, path_l)
    write_block(image, lba_path_m, path_m)
    write_block(image, lba_catalog, build_catalog(bios_cd_lba, efi_lba))

    for name, lba in dirs.items():
        write_block(image, lba, dirs_content[name])

    def putfile(lba, data): write_block(image, lba, padded(data))
    putfile(extents['LIMINE-BIOS-CD.BIN;1'][0], bios_cd)
    putfile(extents['LIMINE.CONF;1'][0], confdata)
    putfile(extents['KERNEL.ELF;1'][0], kernel)
    putfile(extents['LIMINE-UEFI-CD.BIN;1'][0], efi_img)
    putfile(extents['LIMINE-BIOS.SYS;1'][0], bios_sys)
    putfile(extents['BOOTX64.EFI;1'][0], bootx64)
    putfile(extents['README.TXT;1'][0], readme)
    putfile(extents['W12PACK.DAT;1'][0], pack_data)

    # Primary and backup GPT. Limine bios-install will convert this hybrid GPT to MBR.
    entries, primary, backup, backup_entries_lba = make_gpt(total_blocks, efi_lba, efi_blocks)
    # Protective MBR, one EE partition covering the medium.
    mbr = bytearray(512)
    part = 446
    mbr[part+4] = 0xEE
    mbr[part+1:part+4] = b'\x00\x02\x00'
    mbr[part+5:part+8] = b'\xff\xff\xff'
    struct.pack_into('<II', mbr, part+8, 1, min(total_blocks*4-1, 0xFFFFFFFF))
    mbr[510:512] = b'\x55\xaa'
    image[0:512] = mbr
    write_block(image, 1, primary)
    write_block(image, 2, entries)
    write_block(image, backup_entries_lba, entries)
    write_block(image, total_blocks-1, backup)

    OUT.write_bytes(image)
    print(f'Wrote {OUT} ({OUT.stat().st_size} bytes, {total_blocks} ISO blocks)')
    print(f'EFI image partition: LBA {efi_lba}..{efi_lba+efi_blocks-1}')
    print(f'BIOS image LBA: {bios_cd_lba}; EFI El Torito image LBA: {efi_lba}')

if __name__ == '__main__':
    if not (LBIN/'limine').is_file():
        subprocess.run(['make', '-C', str(LBIN)], check=True)
    required = ['limine-bios.sys','limine-bios-cd.bin','limine-uefi-cd.bin','BOOTX64.EFI']
    missing = [name for name in required if not (LBIN/name).is_file()]
    if missing:
        raise SystemExit('Limine package incomplete: ' + ', '.join(missing))
    main()
    subprocess.run([str(LBIN/'limine'), 'bios-install', str(OUT)], check=True)
    print('SHA256:', hashlib.sha256(OUT.read_bytes()).hexdigest())

#!/usr/bin/env python3
"""Independent FAT32 reader for the RAM-backed install image produced by installer_host_test."""
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
IMAGE = Path('/tmp/Windows12_installer_test.img')
if not IMAGE.is_file():
    raise SystemExit('Run tests/installer_host_test first')
disk = IMAGE.read_bytes()

def u16(b, o): return struct.unpack_from('<H', b, o)[0]
def u32(b, o): return struct.unpack_from('<I', b, o)[0]

if disk[510:512] != b'\x55\xaa': raise SystemExit('FAIL: MBR signature')
part = disk[446:462]
if part[0] != 0x80 or part[4] != 0x0C: raise SystemExit('FAIL: active FAT32-LBA primary partition')
part_lba = u32(part, 8)
part_count = u32(part, 12)
bpb = disk[part_lba*512:(part_lba+1)*512]
if bpb[510:512] != b'\x55\xaa' or u16(bpb, 11) != 512: raise SystemExit('FAIL: FAT32 boot sector')
spc = bpb[13]
reserved = u16(bpb, 14)
fats = bpb[16]
fat_sectors = u32(bpb, 36)
root = u32(bpb, 44)
data_lba = part_lba + reserved + fats*fat_sectors
cluster_count = (part_count - reserved - fats*fat_sectors)//spc
if not spc or (spc & (spc-1)) or fats < 1 or fat_sectors < 1: raise SystemExit('FAIL: FAT32 BPB fields')
if (cluster_count+2)*4 > fat_sectors*512: raise SystemExit('FAIL: FAT table too small')
if u32(disk, part_lba*512+1*512) != 0x41615252: raise SystemExit('FAIL: FSInfo lead signature')
if u32(disk, part_lba*512+6*512+0) != 0xEB589057 and disk[(part_lba+6)*512:(part_lba+6)*512+3] != b'\xEBX\x90':
    raise SystemExit('FAIL: backup boot sector')

def cluster_lba(c):
    if c < 2 or c >= cluster_count+2: raise ValueError('cluster out of range')
    return data_lba + (c-2)*spc

def fat_next(c):
    off=c*4
    lba=part_lba+reserved+off//512
    return u32(disk,lba*512+(off%512)) & 0x0FFFFFFF

def read_chain(c):
    seen=set(); out=bytearray()
    while c >= 2 and c < cluster_count+2 and c not in seen:
        seen.add(c)
        lba=cluster_lba(c)
        out.extend(disk[lba*512:(lba+spc)*512])
        n=fat_next(c)
        if n >= 0x0FFFFFF8: break
        c=n
    else:
        raise ValueError('invalid or cyclic FAT chain')
    return bytes(out)

def short_name(e):
    base=e[:8].decode('ascii','replace').rstrip()
    ext=e[8:11].decode('ascii','replace').rstrip()
    return base + ('.'+ext if ext else '')

def lfn_chars(e):
    raw=e[1:11]+e[14:26]+e[28:32]
    return list(struct.unpack('<13H', raw))

def lfn_checksum(sfn):
    value=0
    for x in sfn:
        value=((0x80 if value&1 else 0)+(value>>1)+x)&0xFF
    return value

def list_dir(c):
    raw=read_chain(c)
    entries=[]; lfn=[]
    for off in range(0,len(raw),32):
        e=raw[off:off+32]
        if e[0]==0: break
        if e[0]==0xE5:
            lfn=[]; continue
        if e[11]==0x0F:
            lfn.append(e)
            continue
        if e[11]&0x08:
            lfn=[]; continue
        name=short_name(e)
        if lfn:
            chk=e[:11]
            if all(x[13]==lfn_checksum(chk) for x in lfn):
                units=[]
                for item in sorted(lfn,key=lambda x:x[0]&0x1F): units.extend(lfn_chars(item))
                chars=[]
                for unit in units:
                    if unit in (0,0xFFFF): break
                    chars.append(chr(unit))
                if chars: name=''.join(chars)
        lfn=[]
        first=(u16(e,20)<<16)|u16(e,26)
        entries.append({'name':name,'sfn':short_name(e),'attr':e[11],'cluster':first,'size':u32(e,28)})
    return entries

def find(c, name):
    want=name.upper()
    for e in list_dir(c):
        if e['name'].upper()==want or e['sfn'].upper()==want:
            return e
    raise KeyError(name)

def directory(path):
    c=root
    for item in [x for x in path.split('/') if x]:
        e=find(c,item)
        if not e['attr']&0x10: raise ValueError('not a directory: '+item)
        c=e['cluster']
    return c

def read_file(path):
    parts=[x for x in path.split('/') if x]
    parent=directory('/'.join(parts[:-1]))
    e=find(parent,parts[-1])
    if e['attr']&0x10: raise ValueError('path is a directory')
    return read_chain(e['cluster'])[:e['size']]

# Compare installed payloads with the actual files used to build the Live ISO.
checks = {
    '/limine-bios.sys': ROOT/'limine-binary/limine-bios.sys',
    '/EFI/BOOT/BOOTX64.EFI': ROOT/'limine-binary/BOOTX64.EFI',
    '/WINDOWS12/BOOT/KERNEL.ELF': ROOT/'build/kernel.elf',
    '/WINDOWS12/BOOT/W12PACK.DAT': ROOT/'build/W12PACK.DAT',
}
for path, expected_file in checks.items():
    if read_file(path) != expected_file.read_bytes():
        raise SystemExit('FAIL: installed file differs: '+path)

conf=read_file('/LIMINE.CONF').decode('ascii')
if 'path: boot():/WINDOWS12/BOOT/KERNEL.ELF' not in conf:
    raise SystemExit('FAIL: Limine kernel path missing')
if 'module_path: boot():/WINDOWS12/BOOT/W12PACK.DAT' not in conf:
    raise SystemExit('FAIL: Limine module path missing')

pack=(ROOT/'build/W12PACK.DAT').read_bytes()
if pack[:8] != b'W12PACK1': raise SystemExit('FAIL: W12PACK header')
if not read_file('/WINDOWS12/SITES/HOME.W12').startswith(b'TITLE=Windows12 Home'):
    raise SystemExit('FAIL: installed .W12 home page')
for app in ('CALC.EXR','NOTEPAD.EXR','CLEANER.EXR','SETUP.EXR','FORMAT.EXR'):
    if not read_file('/WINDOWS12/APPS/'+app).startswith(b'EXR1'):
        raise SystemExit('FAIL: installed EXR package '+app)

if not read_file('/SETUP/FORMAT.EXR').startswith(b'EXR1'):
    raise SystemExit('FAIL: Setup format utility missing from /SETUP')
print('PASS: independent FAT32 parser reads installed kernel, W12PACK, Limine, .W12 pages and .EXR apps including FORMAT.EXR.')

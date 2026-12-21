#!/usr/bin/env python3
"""Build the read-only boot package loaded by Limine as W12PACK.DAT."""
from pathlib import Path
import struct
ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'
PACK = BUILD / 'W12PACK.DAT'

SITES = {
    'HOME.W12': '''TITLE=Windows12 Home
Welcome to Windows12_chatgpt_version.
This is the local W12 site home page.
LINK=ABOUT.W12|About Windows12
LINK=DOCS.W12|Documentation
LINK=STORE.W12|App Store
''',
    'WELCOME.W12': '''TITLE=Welcome to Windows12
Welcome to your Windows12 desktop.
Use the Start menu to open Edgre, Files, Downloads and Task Manager.
LINK=HOME.W12|Home
LINK=ABOUT.W12|About Windows12
LINK=DOCS.W12|Documentation
''',
    'ABOUT.W12': '''TITLE=About Windows12
Windows12_chatgpt_version is an independent x86-64 hobby operating system.
Bootloader: Limine 12.11.3.
Filesystem: FAT32 for installed storage; read-only ISO package in live mode.
Executable packages: EXR1 sandboxed built-in app dispatcher.
LINK=DOCS.W12|Technical documentation
''',
    'DOCS.W12': '''TITLE=Windows12 Documentation
Edgre resolves short host names ending in .w12 to local files.
W12 pages support TITLE, body text and one LINK target per line.
EXR1 packages are validated and dispatched to built-in applications only.
The installer targets the selected IDE ATA disk and formats it after one confirmation.
LINK=ABOUT.W12|About this system
''',
    'STORE.W12': '''TITLE=Windows12 App Store
The Store contains local demonstration EXR packages.
Download a package first; installation is a separate action.
LINK=DOWNLOADS.W12|Open Downloads
LINK=HOME.W12|Home
''',
    'DOWNLOADS.W12': '''TITLE=Downloads
Downloaded EXR packages are stored under WINDOWS12/DOWNLOADS when installed.
Use the Downloads application to install a validated package.
LINK=STORE.W12|Open App Store
''',
    'BOUNCE.W12': '''TITLE=Bounce
The bounce page starts three bouncing desktop windows.
LINK=STOP.W12|Stop the bouncing windows
''',
    'STOP.W12': '''TITLE=Stop
The stop page stops the three bouncing desktop windows.
LINK=HOME.W12|Home
''',
}

README = b'''Windows12_chatgpt_version Build 08\r\nLimine 12.11.3 x86-64\r\nThe Live ISO starts in Windows12 Setup; Try Live Mode opens the desktop.\r\nATA PIO uses bounded 10-million-poll waits and 400ns Alternate Status delays.\r\nSector writes flush at FAT32/install transaction boundaries (Build 05 semantics).\r\nFORMAT.EXR id 5 clears the MBR and Windows12 boot markers after one confirmation.\r\nFORMAT.EXR is installed in /SETUP and /WINDOWS12/APPS; data clusters are not wiped.\r\nFAT32 initializes metadata and the root cluster without wiping free data sectors.\r\nW12PACK is indexed in RAM; EXR1 dispatches validated built-in apps only.\r\nDouble-buffered graphics use partial updates for cursor movement.\r\n'''

def exr(app_id: int) -> bytes:
    payload = bytes((0x01, 0xFF))
    h = 2166136261
    for b in payload:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return b'EXR1' + bytes((1, app_id)) + struct.pack('<H', len(payload)) + struct.pack('<I', h) + payload

def main():
    BUILD.mkdir(exist_ok=True)
    files = {}
    k = BUILD / 'kernel.elf'
    if not k.exists():
        raise SystemExit('build/kernel.elf missing; compile kernel first')
    files['KERNEL.ELF'] = k.read_bytes()
    lb = ROOT / 'limine-binary'
    files['LIMINE-BIOS.SYS'] = (lb/'limine-bios.sys').read_bytes()
    files['BOOTX64.EFI'] = (lb/'BOOTX64.EFI').read_bytes()
    files['README.TXT'] = README
    files['LIMINE.CONF'] = (ROOT/'limine.conf').read_bytes()
    for name, text in SITES.items():
        files[name] = text.encode('ascii')
    files['SETUP.EXR'] = exr(4)
    files['CALC.EXR'] = exr(1)
    files['NOTEPAD.EXR'] = exr(2)
    files['CLEANER.EXR'] = exr(3)
    files['FORMAT.EXR'] = exr(5)
    setup_source = ROOT / 'setup' / 'format.exr'
    setup_source.parent.mkdir(parents=True, exist_ok=True)
    setup_source.write_bytes(files['FORMAT.EXR'])

    names = sorted(files)
    header_size = 16 + 48 * len(names)
    offset = (header_size + 15) & ~15
    table = bytearray()
    payload = bytearray(b'\0' * (offset - header_size))
    for name in names:
        data = files[name]
        name_b = name.encode('ascii')[:31]
        entry = name_b.ljust(32, b'\0') + struct.pack('<QQ', offset, len(data))
        table.extend(entry)
        if len(payload) < offset - header_size:
            payload.extend(b'\0' * (offset - header_size - len(payload)))
        payload.extend(data)
        offset += len(data)
        pad = (-offset) & 15
        if pad:
            payload.extend(b'\0' * pad)
            offset += pad
    head = b'W12PACK1' + struct.pack('<II', 1, len(names))
    PACK.write_bytes(head + table + payload)
    print(f'Wrote {PACK} ({PACK.stat().st_size} bytes, {len(names)} entries)')

if __name__ == '__main__':
    main()

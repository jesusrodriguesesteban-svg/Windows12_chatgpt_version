# Development

## Toolchain

The supplied build script requires GCC, GNU binutils (`ld`, `nm`), Python 3, and `sha256sum`. Limine 12.11.3's binary package is already in `limine-binary/`.

```sh
chmod +x build.sh
./build.sh
./tests/run_tests.sh
```

The script compiles a freestanding x86-64 kernel, creates `build/W12PACK.DAT`, builds the hybrid ISO, and writes an adjacent SHA-256 file. Generated artifacts are ignored by Git.

## Host-side validation

```sh
./tests/run_tests.sh
```

The tests exercise FAT32 and installer logic with a RAM-backed ATA device, validate installed-disk contents and Limine installation data, and inspect ISO/El Torito structures. They do not execute the kernel. Separately, the Build 08 installation was tested successfully in VMware Workstation Pro using an IDE virtual disk; QEMU runtime remains untested.

## Source map

| Path | Purpose |
| --- | --- |
| `arch/x86_64/` | x86-64 interrupt handling |
| `apps/` | W12 page and EXR package handling |
| `drivers/` | ATA PIO |
| `fs/` | FAT32 |
| `include/` | Shared interfaces |
| `installer/` | Setup and persistent installation |
| `kernel/` | Kernel, desktop/UI, and W12PACK cache |
| `limine-binary/` | Limine 12.11.3 package and notices |
| `pack/` | W12PACK generation |
| `setup/` | Setup utilities |
| `tests/` | Host tests and validators |


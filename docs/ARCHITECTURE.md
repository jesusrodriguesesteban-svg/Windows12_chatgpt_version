# Architecture

Build 08 is a freestanding x86-64 system. The existing kernel, Limine package, drivers, filesystem and applications are preserved from the supplied source archive.

## Boot and modes

- The Limine 12.11.3 Live ISO has BIOS and UEFI boot entries and opens Windows12 Setup first.
- **Try Live Mode** opens the live desktop.
- Setup installs the kernel, W12PACK and required Limine files to the selected supported IDE/ATA disk, creates a FAT32 volume and writes the installed-disk Limine configuration.
- Installed-system boot uses BIOS/MBR. UEFI support applies to the Live ISO.
- The installed system enters first-run OOBE and subsequently shows the login flow.

## Kernel and graphics

`kernel/main.c` contains the main desktop and UI flow; `kernel/pack.c` handles package loading. x86-64 interrupt handling is under `arch/x86_64/`. The compositor uses a backbuffer and presents cursor rectangles separately from full redraws.

## Storage and installation

`drivers/ata_pio.c` implements ATA PIO access and probes the primary and secondary IDE channels. `fs/fat32.c` implements FAT32 operations. `installer/setup.c` performs persistent installation, locale/OOBE persistence and FORMAT.EXR reset operations. The installer rewrites the selected disk's MBR and creates a FAT32 system volume; use a disposable virtual disk.

## Packaged content and apps

`pack/make_pack.py` builds the Limine W12PACK module from the kernel, boot files, local W12 pages and EXR packages. The kernel indexes package entries and keeps the package in a bounded RAM cache. `apps/w12.c` and `apps/exr.c` contain local-page and EXR package handling.

EXR1 is a constrained built-in dispatch format; it is not an arbitrary native executable loader. EDGRE serves local `.W12` pages and does not provide Internet networking.


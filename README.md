<div align="center">

# Windows12_chatgpt_version

**An independent x86-64 hobby operating system, built from scratch.**

[![Version](https://img.shields.io/badge/version-v0.8.0-blue)](https://github.com/jesusrodriguesesteban-svg/Windows12_chatgpt_version/releases/tag/v0.8.0)
[![Architecture](https://img.shields.io/badge/architecture-x86--64-informational)](#)
[![Bootloader](https://img.shields.io/badge/bootloader-Limine%2012.11.3-lightgrey)](#)
[![Release](https://img.shields.io/badge/release-Build%2008-brightgreen)](https://github.com/jesusrodriguesesteban-svg/Windows12_chatgpt_version/releases/tag/v0.8.0)

</div>

Windows12_chatgpt_version is an independent hobby operating system for x86-64. Build 08 preserves its custom kernel, Limine boot, graphical desktop, local W12 pages, and built-in EXR application dispatcher while adding a Setup-first Live ISO and persistent IDE/ATA installation.

> **Use a new, empty virtual disk.** Setup rewrites the selected disk's MBR and creates a FAT32 partition. This is not a data-preserving upgrade or a secure erase.

## Contents

- [Features](#features)
- [Screenshots](#screenshots)
- [Downloads and SHA-256](#downloads-and-sha-256)
- [Requirements and VM status](#requirements-and-vm-status)
- [Installation](#installation)
- [Build and test](#build-and-test)
- [Repository layout](#repository-layout)
- [Formats and limitations](#formats-and-limitations)
- [Languages](#languages)
- [Contributing and third-party components](#contributing-and-third-party-components)
- [Independence](#independence)

## Features

- Custom x86-64 kernel and Limine 12.11.3.
- Setup-first Live ISO with BIOS and UEFI boot entries; installed-system boot is BIOS/MBR.
- Graphical installer for persistent installation to IDE/ATA storage using FAT32.
- Framebuffer desktop and double-buffered graphics, with PS/2 keyboard and mouse support.
- **EDGRE** local browser for packaged `.W12` pages, with link navigation and history; it is not an Internet browser.
- **FILES**, Task Manager, and built-in `.EXR` app dispatch. EXR1 packages are validated and sent to built-in apps; arbitrary ELF executables are not loaded.
- W12PACK package indexed and cached in RAM.
- `FORMAT.EXR` resets Windows12 boot information and returns the live system to Setup; it does not securely erase disk contents.
- English and Portuguese (Brazil) UI options, including PT-BR/ABNT2 persistence.
- Shutdown message: “Now it is safe to close this VM.”

See [`CHANGELOG.md`](CHANGELOG.md) and the [localized Build 08 release notes](docs/RELEASE_NOTES_v0.8.0.md).

## Screenshots

No runtime screenshots were included with the supplied Build 08 files. This repository does not present mockups or generated images as screenshots. See [`screenshots/README.md`](screenshots/README.md).

## Downloads and SHA-256

Download the ISO, checksum, and supplied source archive from the [Build 08 `v0.8.0` release](https://github.com/jesusrodriguesesteban-svg/Windows12_chatgpt_version/releases/tag/v0.8.0).

The SHA-256 of the supplied ISO is:

```text
91e0a60c1e7fdfb77fe2d8dfc8943b2032b7de114b53a2eb1118cfa4434bc5ea
```

**Linux:** place the ISO and checksum file in the same directory:

```sh
sha256sum -c Windows12_chatgpt_version.iso.sha256
```

**Windows PowerShell:**

```powershell
$expected = ((Get-Content .\Windows12_chatgpt_version.iso.sha256 -Raw).Trim() -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256).Hash.ToLower()
if ($actual -ne $expected) { throw "SHA-256 mismatch" }
"SHA-256 verified"
```

Command Prompt can calculate a hash for manual comparison:

```bat
certutil -hashfile Windows12_chatgpt_version.iso SHA256
```

The `.sha256` file must be used with the exact ISO from that release. The published digest was verified against the supplied ISO bytes.

## Requirements and VM status

Use an x86-64 virtual machine, the Build 08 ISO, and a new empty IDE/ATA virtual disk for installation. The installer targets the first supported ATA disk it detects. The Live ISO supports BIOS and UEFI; the installed system requires legacy BIOS and MBR.

- **VMware Workstation Pro:** Installation successfully tested in VMware Workstation Pro using an IDE virtual disk.
- **QEMU:** Requires `qemu-system-x86_64` and `qemu-img`. Runtime testing has not been performed; compatibility is not claimed.

### VMware Workstation Pro

Create a new 64-bit VM, attach the ISO, add an empty IDE virtual disk, and start the VM. Follow the [Setup steps](docs/INSTALLATION.md#setup-flow). The installed disk boots in legacy BIOS mode.

### QEMU installation (not runtime-tested)

The following is an example launch configuration, not a claim of QEMU compatibility. The disk image is disposable:

```sh
qemu-img create -f raw w12-build08-disk.img 2G
qemu-system-x86_64 \
  -machine pc,accel=tcg \
  -cpu qemu64 \
  -m 512M \
  -cdrom Windows12_chatgpt_version.iso \
  -boot order=d \
  -drive file=w12-build08-disk.img,format=raw,if=ide
```

The installer creates one FAT32 partition of up to 1 GiB. VM settings beyond the successful VMware installation have not been established as universal hardware requirements.

## Installation

1. Verify the ISO checksum.
2. Create an x86-64 VM, attach the ISO as its optical drive, and add a new empty IDE virtual disk.
3. Boot the Live ISO. Setup starts automatically. Select **Try Live Mode** to use the live desktop without installing.
4. For installation, choose language, region, and keyboard, then review the installation/data acknowledgement and license page.
5. Select the disposable IDE/ATA disk and confirm. Setup rewrites its MBR, creates a FAT32 system partition, and copies the system files.
6. Follow the progress and finish pages. Eject the ISO when prompted and restart.
7. Boot the installed disk in legacy BIOS mode. UEFI boot is for the Live ISO only.

For detailed VMware steps and the untested QEMU example, see [`docs/INSTALLATION.md`](docs/INSTALLATION.md).

## Build and test

Requirements: GCC, GNU binutils (`ld` and `nm`), Python 3, and `sha256sum`. Limine 12.11.3's binary package is included.

```sh
chmod +x build.sh
./build.sh
./tests/run_tests.sh
```

The build script produces `Windows12_chatgpt_version.iso` and its `.sha256` file. Host tests use a RAM-backed ATA device and check filesystem/install logic and ISO structure; they do not emulate the kernel's VM runtime. See [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md).

## Repository layout

```text
arch/             x86-64 interrupt handling
apps/             W12 and EXR application handling
drivers/          ATA PIO driver
fs/               FAT32 implementation
include/           Kernel and subsystem interfaces
installer/         Setup and persistent-install logic
kernel/            Kernel, desktop/UI, and package cache
limine-binary/     Limine 12.11.3 package and notices
pack/              W12PACK generator
setup/             Built-in setup utilities
tests/             Host tests and ISO validators
docs/              Installation, architecture, development, and release docs
screenshots/       Genuine runtime screenshots, when available
```

## Formats and limitations

- **W12:** local packaged pages. Current examples include `HOME.W12`, `ABOUT.W12`, and `DOCS.W12`; EDGRE resolves local `.W12` pages and links only.
- **EXR1:** validated packages dispatched to supported built-in applications, not a general ELF loader.
- **W12PACK:** a packaged set of pages, apps, kernel and boot data; the kernel indexes it and caches it in RAM.
- No TCP/IP, DNS, HTTP, or general Internet browser support.
- Installed-system boot is BIOS/MBR; UEFI applies to the Live ISO.
- `FORMAT.EXR` resets boot records; it does not securely erase the disk.

More detail is in [`docs/FILE_FORMATS.md`](docs/FILE_FORMATS.md) and [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Languages

The OS UI currently offers English (United States) and Portuguese (Brazil). Documentation is primarily in English, with summaries in Portuguese (Brazil) and Spanish.

<details>
<summary>Português (Brasil)</summary>

Windows12_chatgpt_version é um sistema operacional independente de hobby para x86-64. A Build 08 oferece kernel próprio, Limine 12.11.3, instalador gráfico, instalação persistente em disco IDE/ATA com FAT32, desktop com double buffering, teclado e mouse PS/2, EDGRE para páginas locais `.W12`, FILES e aplicativos internos `.EXR`. EDGRE não acessa a Internet. O sistema instalado inicializa por BIOS/MBR; UEFI é compatível apenas com a ISO Live.

A instalação da Build 08 foi testada com sucesso no VMware Workstation Pro usando um disco virtual IDE. QEMU ainda não foi testado em runtime. Use um disco virtual vazio: o Setup altera o MBR e cria uma partição FAT32.

Baixe a ISO e o arquivo `.sha256` na [release v0.8.0](https://github.com/jesusrodriguesesteban-svg/Windows12_chatgpt_version/releases/tag/v0.8.0). No Linux, execute `sha256sum -c Windows12_chatgpt_version.iso.sha256`. No PowerShell, compare `Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256` com o hash do arquivo `.sha256`.

</details>

<details>
<summary>Español</summary>

Windows12_chatgpt_version es un sistema operativo independiente de hobby para x86-64. Build 08 incluye kernel propio, Limine 12.11.3, instalador gráfico, instalación persistente en disco IDE/ATA con FAT32, escritorio con doble búfer, teclado y ratón PS/2, EDGRE para páginas locales `.W12`, FILES y aplicaciones internas `.EXR`. EDGRE no accede a Internet. El sistema instalado arranca mediante BIOS/MBR; UEFI solo se admite para la ISO Live.

La instalación de Build 08 se probó correctamente en VMware Workstation Pro con un disco virtual IDE. QEMU aún no se ha probado en runtime. Usa un disco virtual vacío: Setup modifica el MBR y crea una partición FAT32.

Descarga la ISO y el archivo `.sha256` desde la [versión v0.8.0](https://github.com/jesusrodriguesesteban-svg/Windows12_chatgpt_version/releases/tag/v0.8.0). En Linux, ejecuta `sha256sum -c Windows12_chatgpt_version.iso.sha256`. En PowerShell, compara `Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256` con el hash del archivo `.sha256`.

</details>

## Contributing and third-party components

See [`CONTRIBUTING.md`](CONTRIBUTING.md). Limine and other bundled third-party components retain the licenses and notices included in `limine-binary/` and [`THIRD_PARTY_NOTICES.txt`](THIRD_PARTY_NOTICES.txt). No license has been selected for the project's own code; no project `LICENSE` file is provided.

## Independence

This is an independent hobby project and is **not affiliated with, endorsed by, or sponsored by Microsoft**. Microsoft and Windows are trademarks of Microsoft Corporation. The project uses its own implementation and assets.

# Changelog

This changelog records the supplied Build 08 source snapshot. Entries describe the project as provided; they do not imply unperformed runtime compatibility testing.

## [0.8.0] - Build 08

### Added

- Setup-first graphical Live ISO with language, region, keyboard, disk, install confirmation, progress, and restart pages.
- Persistent PT-BR/ABNT2 locale and region settings, plus first-run username and offline preference storage.
- `FORMAT.EXR` built-in app package and Files app listing.
- Linux build script and host-side validation suite.

### Changed

- Preserved the existing x86-64 kernel, Limine 12.11.3 boot flow, desktop, W12 pages, EXR1 dispatcher, and filesystem implementation.
- Added ATA wait bounds and transaction-level flush behavior documented in the Build 08 release notes.
- Retained a RAM-indexed W12PACK cache and double-buffered framebuffer compositor.

### Known limitations

- EDGRE displays local `.W12` pages; TCP/IP, DNS, HTTP, and Internet browsing are not implemented.
- EXR1 dispatches validated built-in apps; it is not a general native executable loader.
- Installed-disk boot is BIOS/MBR. UEFI boot is available for the Live ISO only.
- Host tests do not emulate kernel boot or an ATA controller. The Build 08 installation was tested successfully in VMware Workstation Pro using an IDE virtual disk; QEMU runtime remains untested.
- FORMAT.EXR resets boot information but does not securely erase all disk data.


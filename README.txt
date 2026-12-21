Windows12_chatgpt_version - Build 08
=====================================================
Architecture: x86-64
Bootloader: Limine 12.11.3
Live ISO: BIOS + UEFI boot entries
Installed system: BIOS/MBR boot from a FAT32 primary partition

BOOT FLOW
---------
- The Live ISO starts directly in the fullscreen Windows12 Setup wizard.
- Try Live Mode leaves Setup and opens the existing graphical desktop.
- Setup pages: language/region/keyboard, installation type and data acknowledgement,
  license agreement, disk selection and format confirmation, ready-to-install summary,
  progress, and remove-ISO/restart finish page.
- The installed Limine configuration sets mode=installed, which skips Setup and
  opens first-run OOBE on first HDD boot. Subsequent boots open the login screen.
- PT-BR selection translates Setup, buttons, progress, OOBE and system UI using
  ASCII-safe strings compatible with the current bitmap font. The selected locale,
  keyboard label and region are persisted in LOCALE.CFG.

PRESERVED DESKTOP / APPLICATION FEATURES
----------------------------------------
- Existing x86-64 kernel, Limine requests, desktop, taskbar, Start menu and login.
- Edgre local .W12 domain/page handling, link navigation and back/forward history.
- Files, Recycle Bin, Calculator, Notepad, Task Manager, Downloads and Setup windows.
- First-run OOBE collects a local username and offline preference; these settings are
  persisted and the username is shown on subsequent login screens.
- PS/2 mouse and keyboard polling; mouse cursor uses save-under drawing.
- bounce.w12 opens three animated desktop windows; stop.w12 stops them.
- EXR1 package validation and dispatch to built-in Calculator, Notepad, Setup,
  visual Cleaner and Format utility applications. EXR1 is not an arbitrary native ELF loader.
- The Cleaner visual effect is confined to the Windows12 framebuffer and ends on
  restart. No host OS processes or files are accessed.

FORMAT.EXR
----------
- Packaged as FORMAT.EXR and installed to /SETUP/FORMAT.EXR and
  /WINDOWS12/APPS/FORMAT.EXR; the Files app lists it as a system utility.
- EXR1 app id 5 is validated by the existing constrained built-in dispatcher.
- The utility uses one explicit confirmation, clears the MBR sector, clears the
  primary/backup Windows12 boot markers when present, flushes the IDE disk and
  switches the live kernel directly to Setup. An absent Windows12 marker does not
  block the MBR reset.
- It does not erase the free data area or overwrite file clusters. It makes the
  installed disk unbootable until Setup is run again and Limine is reinstalled.

GRAPHICS / PACKAGE CACHE
-----------------------
- The Limine W12PACK.DAT module is validated and copied into a bounded 2 MiB RAM
  cache once during boot. Its entry table is indexed; packaged page/app opens are
  RAM-backed rather than synchronous ATA reads.
- The compositor draws into a 1920x1200 maximum backbuffer when the framebuffer
  fits. Cursor movement presents only the old/new cursor rectangles; full redraws
  present the complete backbuffer.

ATA / FAT32 INSTALLER
--------------------
- ATA PIO probes primary/secondary master/slave IDE slots (0x1F0 and 0x170) and
  supports LBA28/LBA48 commands. Setup selects the first detected supported ATA disk.
- ATA waits are bounded at 10,000,000 polls; four Alternate Status reads provide
  the 400 ns delay, and ERR/DF are checked after BSY clears.
- Sector writes complete without a per-call cache flush, matching the Build 05
  transaction model. FAT32 operations flush at transaction boundaries; Setup
  flushes the completed boot-stage write. This avoids repeated CACHE FLUSH E7
  commands while formatting/creating FAT32 metadata on fresh VMware VMDKs.
- CACHE FLUSH E7 remains explicit and is sent after completed filesystem/install
  write transactions.
- FAT32 writes the MBR, BPB, FSInfo, backup boot sectors, FAT copies and root cluster.
  It intentionally does not zero the entire free data area during formatting.
- The installer creates one active FAT32-LBA primary partition starting at LBA 2048,
  up to 1 GiB, and copies the kernel, W12PACK.DAT, Limine BIOS/UEFI files, pages and
  built-in EXR packages. It installs Limine 12.11.3 BIOS MBR/stage2 at the expected
  reserved sectors and writes an installed-disk limine.conf.
- The installation rewrites the selected virtual disk's MBR and creates a new FAT32
  system volume. Use a new/empty IDE virtual disk for installation. Formatting is
  not a secure erase of every old data sector.
- Installed-disk boot is BIOS/MBR. UEFI boot is supported for the Live ISO only.

SETUP DESIGN REFERENCE
----------------------
The original Windows12 Setup flow is informed by Microsoft documentation for
Windows 11 installation media: language and keyboard selection, clean-install
acknowledgement, license acceptance, disk/partition selection, Ready to install,
copy/install phases, restart and first-run OOBE. Windows12 uses its own layout,
labels, graphics and implementation.
References:
- https://support.microsoft.com/pt-br/windows/deployment/install-upgrade/reinstall-windows-with-the-installation-media
- https://learn.microsoft.com/en-us/windows-hardware/manufacture/desktop/windows-setup-installation-process?view=windows-11

BUILD
-----
Linux build requirements: gcc, binutils (ld, nm), Python 3 and sha256sum.
The Limine 12.11.3 binary package is included.

  ./build.sh
  ./tests/run_tests.sh

Outputs:
  Windows12_chatgpt_version.iso
  Windows12_chatgpt_version.iso.sha256

TEST SCOPE / LIMITATIONS
------------------------
Host-side tests use a RAM-backed ATA device. They verify FAT32 format, MBR, VFAT
long names, directory/file writes, remount persistence, installer payload copying,
PT-BR/ABNT2 locale persistence, OOBE username/preferences persistence, FORMAT.EXR
marker clearing, Limine MBR/stage2 byte comparison, and ISO9660/El Torito BIOS/UEFI
structure. They do NOT emulate the x86-64 kernel or exercise a real VMware ATA
controller. The Build 08 installation was tested successfully in VMware Workstation Pro
using an IDE virtual disk. QEMU runtime has not been tested.

Known limitations:
- No TCP/IP networking or Internet browser engine.
- Edgre resolves local .W12 pages; no DNS/HTTP stack exists.
- EXR1 launches only validated built-in apps, not arbitrary x86-64 executable files.
- Installed system boot is BIOS/MBR; UEFI is Live ISO only.

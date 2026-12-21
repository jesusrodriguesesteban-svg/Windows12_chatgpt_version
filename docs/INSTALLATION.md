# Build 08 installation

## Before you start

- Use an x86-64 virtual machine.
- Attach the Build 08 ISO as the optical drive.
- Add a **new, empty IDE/ATA virtual disk**. The installer targets the first supported ATA disk it detects.
- Back up anything important. Setup rewrites the selected disk's MBR and creates a FAT32 system volume. It is not a data-preserving upgrade or a secure erase.

The Live ISO supports BIOS and UEFI boot. The installed system uses BIOS/MBR boot and needs legacy BIOS enabled for its first HDD boot.

## QEMU example

This example has not been runtime-validated by the supplied project tests:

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

The installer creates one FAT32 partition of up to 1 GiB. Keep the disk image disposable.

## VMware Workstation Pro

Create an x86-64 VM, attach the ISO, configure a new empty IDE virtual disk, and use legacy BIOS for the installed-disk boot. UEFI can be used to boot the Live ISO, but is not supported for the installed system. The Build 08 installation was tested successfully in VMware Workstation Pro using an IDE virtual disk.

1. Create a new VM and select a 64-bit guest type.
2. Attach the Build 08 ISO as the virtual CD/DVD.
3. Add a new empty IDE virtual disk; do not use a disk with data you need.
4. Start the VM and select the language, region, and keyboard in Setup.
5. Acknowledge the installation terms, select the target disk, and confirm.
6. Wait for installation to finish, eject the ISO, and restart.
7. Boot the installed disk using legacy BIOS.

The installer rewrites the selected MBR and creates a FAT32 partition. Use a disposable disk.

## Setup flow

1. Boot the Live ISO; Windows12 Setup opens automatically.
2. Choose language, region, and keyboard.
3. Choose installation and review the data/format acknowledgements and license page.
4. Select the disposable ATA disk and confirm the target.
5. Wait for the install progress and follow the finish page to eject the ISO and restart.
6. Boot the installed disk in legacy BIOS mode.

The host-side test suite does not exercise the VM runtime flow. VMware Workstation Pro installation has been tested successfully as stated above; QEMU remains untested.


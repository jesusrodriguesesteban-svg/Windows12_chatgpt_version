# File formats

This document describes only formats implemented by the supplied Build 08 source.

## W12 local pages

W12 pages are local text files included in W12PACK. The current package includes `HOME.W12`, `WELCOME.W12`, `ABOUT.W12`, `DOCS.W12`, `STORE.W12`, `DOWNLOADS.W12`, `BOUNCE.W12`, and `STOP.W12`.

A page may contain a `TITLE=` line, body text, and local `LINK=` entries. The link representation used by the package is `LINK=TARGET.W12|Link label`. EDGRE resolves page names locally and maintains link navigation history. It does not implement DNS, HTTP, TCP/IP, or general Internet access.

For example, the packaged page `HOME.W12` links to `ABOUT.W12` and `DOCS.W12`. Names such as `home.w12`, `about.w12`, and `docs.w12` refer to those example pages; the archive stores them in uppercase.

## EXR1 applications

EXR packages begin with the `EXR1` signature and version byte. The header includes an application ID, payload length and FNV-1a payload checksum. The current validator accepts a two-byte built-in payload (`0x01`, `0xFF`) and IDs 1 through 5, which the kernel dispatches to supported internal applications.

This is not a general bytecode VM or an ELF loader. Arbitrary native executable files are not run. `FORMAT.EXR` uses built-in app ID 5 and is separately validated before the reset flow.

## W12PACK

`pack/make_pack.py` creates the read-only package loaded as `W12PACK.DAT`. It contains the kernel, Limine boot files, setup text, `.W12` pages, and built-in `.EXR` packages. The `W12PACK1` header records the package version and entry count; indexed entries point to named data in the package. The kernel validates/indexes entries and keeps the package in a bounded RAM cache for page and app access.


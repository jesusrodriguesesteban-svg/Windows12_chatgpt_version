# Contributing

Thanks for your interest in Windows12_chatgpt_version. Contributions should preserve the existing kernel, Limine integration, drivers, and Build 08 behavior unless a change is intentionally proposed and documented.

## Before changing code

- Describe the problem and the expected behavior.
- Report bugs with reproducible steps and the VM configuration when relevant; suggest features with the intended user-visible behavior.
- Keep changes focused and avoid claiming hardware or VM compatibility without a runtime test.
- Do not include credentials, tokens, private data, or copyrighted assets without permission.
- Preserve and update applicable third-party notices when changing bundled components.

## Build and validate

Install GCC, GNU binutils (`ld` and `nm`), Python 3, and `sha256sum`, then run:

```sh
chmod +x build.sh
./build.sh
./tests/run_tests.sh
```

The host test suite uses a RAM-backed ATA device. The Build 08 installation was tested successfully in VMware Workstation Pro using an IDE virtual disk; QEMU runtime remains untested. For any further runtime test, report the exact VM configuration and distinguish observed results from host-side test results.

## Pull requests

Include a concise description, the reason for the change, validation commands and their results, and any known limitations. Include screenshots only when they are genuine captures of the running system.

## License status

No license has been selected for the project's own code. Do not assume that public availability grants permission to reuse or redistribute it. Bundled third-party components retain the licenses and notices included with them.

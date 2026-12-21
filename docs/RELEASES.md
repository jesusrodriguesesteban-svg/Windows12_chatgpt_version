# Releases

Build releases use version tags so later builds can be published independently.

## Build 08 (`v0.8.0`)

Release title: **Windows12_chatgpt_version — Build 08: The Installation Release**

The GitHub release assets are:

- `Windows12_chatgpt_version.iso`
- `Windows12_chatgpt_version.iso.sha256`
- `Windows12_chatgpt_version_build08_source.zip`

The source tree is also part of the repository tag. The checksum file must be generated from the exact ISO uploaded to the release. Never publish a manually typed or estimated hash.

## Future releases

For each future build:

1. Update the changelog and localized release notes with verified changes and known limitations.
2. Run the documented build and host tests; report runtime VM testing separately.
3. Verify that the ISO and its checksum match, and review all source/assets before publishing.
4. Tag the reviewed source snapshot and attach the ISO, matching checksum file, and source archive.


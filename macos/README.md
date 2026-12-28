# macOS universal build

Source for the self-contained macOS executable distributed as `../sony-guid-setter`.
Both Intel (`x86_64`) and Apple Silicon (`arm64`) slices target macOS 11 or later.
libusb 1.0.29 is linked statically; only Apple system libraries/frameworks are
dynamically linked. The included libusb source is unmodified.

## Build and test

With Xcode Command Line Tools installed, run from this directory:

```bash
bash build.sh
cp -p dist/rawshare-guid-setter ../sony-guid-setter
```

The default build is offline and verifies the checksum of `vendor/libusb-1.0.29.tar.bz2`.
It builds the library and executable separately for each architecture, runs the
protocol tests on each architecture this Mac can execute, merges the results with
`lipo`, and applies an ad hoc signature by default. Testing x86_64 on Apple
Silicon requires Rosetta. The build output retains its original `rawshare-guid-setter` name; the
copy above gives it the repository's public executable name.

`RAWSHARE_BUILD_DIR` and `RAWSHARE_DIST_DIR` may override build/output directories.

For a Developer ID–signed release, use an installed Developer ID Application
identity with its private key:

```bash
RAWSHARE_SIGNING_IDENTITY="Developer ID Application: Your Name (TEAMID)" bash build.sh
cp -p dist/rawshare-guid-setter ../sony-guid-setter
```

This enables hardened runtime and requests a secure timestamp, so signing requires
network access. Certificate/private-key material stays in the macOS keychain.
The signing identifier is `io.rawshare.sony-guid-setter`.
Signing does not submit the executable for Apple notarization. The separate
`.command` launcher remains unsigned; Git does not preserve the extended
attributes used to sign a standalone shell script.

## Behavior

The tool sends the same 31-byte command and 8,192-byte RawShare GUID payload as
the browser implementation. It validates complete transfers and the 13-byte
response's signature, command tag, success status, and zero unprocessed bytes.
It accepts Sony Mass Storage Bulk-Only Transport or vendor-specific interfaces,
rejects ordinary PTP/MTP interfaces, and requires explicit selection if multiple
compatible devices are connected.

Use `../sony-guid-setter --help` for options. The default operation asks for
confirmation; `--check` claims/releases the interface without sending the GUID
command; `--list` only lists Sony devices; `--yes` allows a scripted write.
Native access may require `sudo` to temporarily release macOS's USB driver.

Protocol tests and command-line smoke checks passed on arm64 and x86_64 via
Rosetta. Camera activation has not yet been verified on physical hardware.
The distributed executable is Developer ID–signed with hardened runtime and a
secure timestamp. It is not yet notarized.

## Library source and notices

See `THIRD-PARTY-NOTICES.txt`, `vendor/COPYING.libusb`, and the complete library
source in `vendor/libusb-1.0.29.tar.bz2`. The tool's source and build script are
included so it can be inspected, rebuilt, and relinked against a modified libusb.

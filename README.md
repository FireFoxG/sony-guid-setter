# Sony GUID Setter

Set the registered computer destination on compatible Sony cameras so you can use
**Send to Computer**, for example with [RawShare](https://rawshare.app).

## Download

**[Download the ZIP](https://github.com/FireFoxG/sony-guid-setter/archive/refs/heads/master.zip)**
and extract it before running. Or download individual files:

- **macOS 11+ — Intel and Apple Silicon:** [launcher](https://raw.githubusercontent.com/FireFoxG/sony-guid-setter/master/Set%20Camera%20GUID.command) + [universal executable](https://raw.githubusercontent.com/FireFoxG/sony-guid-setter/master/sony-guid-setter). Keep both in the same folder. **libusb is included; no Homebrew or Python needed.**
- **Windows:** [sony-guid-setter.exe](https://raw.githubusercontent.com/FireFoxG/sony-guid-setter/master/sony-guid-setter.exe).

## macOS

1. Connect the camera with a USB data cable and select **Mass Storage** USB mode.
2. Double-click **Set Camera GUID.command**. If blocked, see [Apple’s instructions](https://support.apple.com/en-us/102445).
3. Enter your Mac login password if prompted, then type **yes** to confirm the write.
4. After the camera confirms the write, disconnect USB and start **Send to Computer**.

For Terminal users:

```bash
sudo ./sony-guid-setter          # Set GUID, with confirmation
sudo ./sony-guid-setter --check  # Check USB access without writing the GUID
```

If individual downloads lose executable permissions, run
`chmod +x "Set Camera GUID.command" sony-guid-setter` in their folder.
The macOS executable is Developer ID–signed but not yet notarized.

## Windows

Open PowerShell in the downloaded file's folder and run:

```powershell
.\sony-guid-setter.exe -g -a
```

Check the output for errors before disconnecting. A compatible USB driver may be
required; see [libusb's Windows guide](https://github.com/libusb/libusb/wiki/Windows#driver-installation).

## Source

macOS source, offline build instructions, tests, and libusb notices are in
[macos/](macos/). The original Windows implementation is `sony-guid-setter.c`.

Based on [falk0069/sony-pm-alt](https://github.com/falk0069/sony-pm-alt).
Thanks to Pete Batard, Alan Stern, and Clemens Fruhwirth.

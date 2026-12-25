# YADOKARI first start

## Prepare the card

Choose the `pi4` or `pi5` file for your board on [Releases](https://github.com/Bongorian/yadokari/releases/latest). For a new card, extract the `.img.zip` and write the `.img` to the entire card. This erases it. Insert the card before powering on. Allow Recovery to expand DATA on first boot.

Already using an official A/B card? Back up your work and follow the [signed update guide](firmware-updates.md) with the `.gup` file.

## Connect and play

1. Connect the MASCHINE MK3 to USB-A on a Raspberry Pi 4 or 5 with at least 4 GB RAM. Power the Pi and controller as described in the [hardware guide](hardware.md).
2. Connect LINE OUT to your monitors and PHONES for cueing. Begin with the volume down.
3. Press PAD MODE and tap a pad. Use STEP to edit notes and PLAY or STOP to control playback. BROWSER opens the preset and kit library.
4. To find another page, hold SHIFT + PAGE RIGHT and push the 4-D encoder. Turn, then push again. Release PAGE RIGHT to close the overlay.

## Save a song

Press FILE → Top7 PROJECT → Top3 NEW. SAVE asks for a name on the first save. SAVE AS creates a separate song. OPEN recalls one. Wait for the completion message before powering off. To move a song and its samples, use COLLECT and copy the entire export folder.

## Transfer and update

- **Ethernet** — Connect to the same network as the computer. Open SETTINGS → SYSTEM → FILE TRANSFER and press START. Open the displayed address and enter the connection code. Use CLOSE before playing again.
- **USB-C** — Follow the [USB transfer instructions](reference/usb-files.md). The file tool communicates directly with the firmware.
- **Firmware** — Use the [signed update procedure](firmware-updates.md) to preserve DATA and recovery. Writing an entire SD image replaces the contents of the card.

[User manual](user-manual.md) · [日本語マニュアル](user-manual.ja.md) · [Known limitations](known-limitations.md)

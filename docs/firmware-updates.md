# Firmware updates

## Choose a download

1. Back up songs, kits, presets and samples. Check the board model and select **pi4** or **pi5** on [Releases](https://github.com/Bongorian/yadokari/releases/latest).
2. Download `SHA256SUMS` and the file for your board. On Linux, run `sha256sum -c SHA256SUMS --ignore-missing` in the download directory. Check that the file you chose reports `OK`.
3. For a fresh card, follow [first start](device-start.md) with the `.img.zip`. Writing the image erases the card.
4. For an official A/B installation, use the signed `.gup` directly. Finish recording and close file transfer.

The signed update preserves DATA and Recovery. A custom card requires an update signed by its own trusted key. See the [update threat model](update-threat-model.md).

Check [older receivers](known-limitations.md#updates-and-signing) and [TALK compatibility](known-limitations.md#content-and-formats) before updating. Keep the pre-upgrade DATA backup separate from later saves.

## Install a signed update from the card

1. With the Pi powered down, mount the card on your computer. Copy the matching `.gup` to the root of **DATA** as `UPDATE.GUP`. Eject the card, return it to the Pi and power on.
2. In the running application, save your work and stop playback. Hold **SHIFT** and press **SETTINGS**. Release SHIFT and push **4-D** to confirm entry into update mode.
3. Press **Top3 SD**. Keep power connected during transfer and verification. If verification fails, check the file and board selection before retrying.
4. When the update is ready, press **Top5 TRY**. After the trial boots, check the displays, pads and audio promptly. An unconfirmed trial returns to Recovery after two minutes.
5. If the trial works, stop playback and repeat **SHIFT + SETTINGS** and the **4-D** confirmation. Press **Top6 CONFIRM** to keep the update, then **Top7 BOOT**. If the trial fails, leave it unconfirmed.

Recovery also offers **SD** for offline installation. The menu labels above refer to the eight buttons along the top of the displays.

## Invariants

- An online update replaces only `KERNEL.IMG` in the inactive slot. The immutable recovery and DATA are never replaced.
- The journal uses only reserved sectors 16/32, after verification of the GSD1 marker/MBR. No runtime formatting and no out-of-range raw writes are performed.
- The GUP1 signature, image hash and version checks must pass. A wire-format change that includes GJR1 is given a version.
- `UPDATE_PUBLIC_KEY` is a raw public key. A signing private key is never added to Git. The key corresponding to the existing card is used.

## Developer tools and transfer

```sh
python3 tools/update/prepare.py --help
python3 tools/update/remote.py --help
make update-test
```

The USB and Ethernet remote tools compare the package with the board reported in STATUS. When the receiver has no board field, supply `--board pi4` or `--board pi5` after checking the physical board. The low-level `update.py send` command always requires this argument. A mismatch stops the transfer. Use a matching package if the display shows WRONG OR MISSING BOARD.

Give `prepare.py` an existing `--key-dir`, a `--version` greater than the current highest, and a new `--output-dir`. `--label` is an ASCII identifier of at most 27 bytes. The Circle/toolchain paths follow the [setup](pi4-development-setup.md). The app and recovery are built, but this does not mean the recovery is replaced over an online transfer.

## Card layout and access

`tools/update/provision.py` creates four partitions. New images include DATA/REMOTE.ON. Remove it and reboot to disable remote control and diagnostics. On Pi 5 the release USB CDC port still enumerates for STATUS. Unattended USB file transfer requires the marker, including sessions opened with MGF1 OPEN.

| Bootloader partition | Volume | Purpose |
|---|---|---|
| 1 | BOOT | Independent Recovery and boot selection |
| 2 | A | Initially confirmed application |
| 3 | B | Alternate signed update slot |
| 4 | DATA | Songs, factory originals, samples and the REMOTE.ON marker |

Recovery expands the provisioned DATA volume on first boot when the card has more space. Its progress is recorded separately from the firmware journal. An interrupted expansion resumes in Recovery. The provisioner accepts an initial DATA capacity of 64–32768 MiB (release default 1024). The final filesystem must fit FAT32 cluster and MBR limits. STATUS partition numbers use the table above.

| Operation | Required conditions |
|---|---|
| Browser file transfer | Start FILE TRANSFER locally, Ethernet link and DHCP, then enter the displayed code. |
| USB file transfer | Physical USB-C connection to the normal app, DATA/REMOTE.ON, valid A/B layout, journal and boot identity. Recording, file jobs, diagnostics and update mode must be idle before the session starts. |
| Remote diagnostics | Valid A/B layout and journal, DATA/REMOTE.ON and boot identity. The diagnostic request must be accepted in the current mode. |
| Signed update | Prepared A/B layout, supported board/EEPROM, armed update mode, matching public key and higher version. USB-C and wired Ethernet use the same verifier. |
| Offline update | Put UPDATE.GUP in DATA, enter Recovery, then verify and apply it. |

On the USB CDC stream, send `!GBX1 FILESSTART\n` or `!GBX1 FILESSTOP\n`. Replies are `GBX1 RESULT command=40 ok=1` for start and `command=41 ok=1` for stop, with `ok=0` on rejection. Both operations are idempotent while permitted. USB STATUS in the normal app includes `usb_files=0` or `1`. ENTER is for firmware updates. Start the file session directly from normal operation.

The physical USB host has the same admission requirements as a remote diagnostic and can read or modify supported user files without a display code. File data travels in MGF1 frames. Neither command opens a network listener. Ethernet and UART control cannot start this session. Screen-started browser transfer continues to require the displayed code. See the [USB CLI procedure](reference/usb-files.md).

The optional early-board EEPROM acknowledgement requires physical verification. The public firmware is the reference implementation for Recovery, tryboot and signed updates.

Transfer the generated `update.gup` with `remote.py`. On a connection where no TTY is assigned to USB CDC, `--raw-usb` can be used. Before running, finish any recording and file processing, and check the STATUS, version, partition and tryboot recorded by the update tool.

By default, remote leaves the Trial unconfirmed. `--confirm-identity-only` is an option that confirms on identity information alone; it is not a health check of the audio, screens or SD. In addition to the target version and slot being correct, record the check results for the changed functions before confirming. Success or failure is never judged by a timeout alone; the STATUS and the Recovery state are cross-checked.

After confirmation, record the version/highest, phase and error of a normal reboot. Building, signature verification, Trial, confirmation, normal boot and actual-sound checks are recorded separately. For power loss, the design target at each point — during transfer, during writing, with a Trial unconfirmed, and during boot after confirmation — is recovery without bricking. This procedure alone does not prove the safety of WLAN or of all external devices.


## Rebuild an SD image on a host

1. Before any recovery attempt, back up the **entire original SD card** to a regular image file, including its partition table, boot slots, journal and DATA. Keep this backup.
2. Run `python3 tools/update/recover.py --help` for the board's factory, recovery and boot-file arguments. Supply the complete backup as the input and a separate, new path as the output.
3. Wait for the protected DATA SHA-256 readback to pass before writing the resulting image to a card. The provisioner supports an integer number of MiB from 64 to 32768 inclusive for FAT32 DATA. A card expanded beyond that range or to a fractional MiB cannot be rebuilt with this tool. The size restriction applies to the DATA partition.

## Explicit remote diagnostics

`UITEST` is screen cycling only; `OPTTEST` is an explicit, continuous UI → DSP4 → Fluid qualification. A UI completion marker is never confused with the completion of another diagnostic. `DEPLOYCHECK` is a dedicated functional check: it inspects long-song editing, TWIN, production operations and MODULE/Layer display, and returns to the original Project. While STATUS shows `diagnostic_busy=1`, no other diagnostic, update or transfer can be started. STATUS/LOG can be read.

```sh
python3 tools/testing/deployment_check.py --network DEVICE_IP --version VERSION --command DEPLOYCHECK --output build/deploy-check.json
```

The runner sends the request exactly once, and keeps read observations going through communication delays during processing. It sets a 20-second wait for each individual response and an overall deadline, and checks the completion marker, the release of busy, version/error and uptime separately. This is not proof that panel input physically took effect, nor of how anything sounds.

The working snapshot for update preparation is saved to `GROOVE/Update-Recovery.mgxs`. `PROJECTS/Recovery.mgxs` and the locator of the current song are not save destinations for update preparation.

Observation of `SAVETEST` can also be done with the same runner's `--command SAVETEST`. On a successful save, the diagnostic stages its own fresh Song under PROJECTS, checks FILES discovery and reads it back through the temporary-generation loader. It then removes its probe files. Busy is judged from the actual asynchronous job, not from the selected save path, and a failed start leaves no permanent busy behind. `--verify-admission` uses the same synchronous client to verify the rejection of ENTER / another diagnostic / USB file OPEN, and requires PyUSB and USB access rights.

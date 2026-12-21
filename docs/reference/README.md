# Reference data

Canonical data files and protocol references that the code and the
other documents point at. The current specification of the product
itself lives in the [docs index](../README.md) and the source.

- [themes.json](themes.json) defines the five display palettes, their indexed pad selection colours and the default OCEAN palette. Run `python3 tools/ui/themes.py` to regenerate the firmware table.
- `engine-schema.json` — the machine schema for the factory content
  catalog (see [factory library](../factory-library.md)).
- [USB file transfer (MGF1)](usb-files.md) — the wired file-transfer
  protocol and CLI shared with the Wi-Fi file door.

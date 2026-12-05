# Hamdoku — a hamster Queens puzzle for the Nintendo 3DS

[日本語](README.md) | English

A puzzle game you **install as a CIA** on a 3DS with custom firmware (CFW). The rules are the same as
Meowdoku / LinkedIn Queens, with hamsters. It updates itself from GitHub Releases and is available in
Japanese and English.

## Install

If your 3DS has **FBI**, scan this QR code:

<p align="center"><img src="docs/install-qr.png" width="240" alt="QR code to install hamdoku.cia"></p>

1. On the 3DS, open **FBI → Remote Install → Scan QR Code**.
2. Scan the QR code above (show this page on a PC screen).
3. Choose **SD** as the destination and install.
4. Launch **Hamdoku** from the HOME Menu.

The QR code always points to the latest release's `hamdoku.cia`. If it does not load, download `hamdoku.cia` from the
[latest release](https://github.com/Monta0127/hamdoku-3ds/releases/latest), copy it to the SD card and install it with FBI
(**SD → the file → Install CIA**).

## How to play

- The board is n×n (5×5 to 10×10) and split into n coloured regions.
- Put **exactly one hamster in every row, every column and every coloured region.**
- Hamsters may **not touch each other, not even diagonally.**
- Every puzzle has exactly one solution and can be solved by logic alone.

| Control | Action |
|---|---|
| Touch | Tap a cell: 1st tap = ×, 2nd = hamster, 3rd = clear |
| D-pad / A | Move the cursor / cycle × → hamster → clear |
| B / X | Clear / toggle × |
| Y / L / R | Hint / undo / toggle "auto ×" (faint marks on cells a hamster rules out) |
| START | Pause menu |

Menus: D-pad Up/Down (Left/Right too on the size screen) to choose, **A** to confirm, **B** to go back.
The language (Japanese / English) and updates are in **Title > Settings**.

## Updates

**Title > Settings > Check for updates > Install** updates to the latest GitHub release (the startup check can be turned off
in Settings). The update information is signed; if the signature or SHA-256 does not match, nothing is installed.
The 3DSX build can only check for updates; installing needs the CIA build.

## Build

You need devkitARM, libctru, citro2d, mbedtls (`sh tools/build_mbedtls.sh`), and makerom and bannertool in `tools/bin/`.

```bash
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
make          # out/hamdoku.3dsx
make cia      # out/hamdoku.cia
make test     # host-side unit tests
```

To release a new version, raise `VERSION` (`1.M.P`, M ≤ 63, P ≤ 15), run the command below and attach `out/hamdoku.cia` and
`out/update.json` to a GitHub release. The CIA's internal version rises automatically with `VERSION`. Keep the signing key
`keys/update_signing.key` secret and backed up.

```bash
make release UPDATE_BASE_URL=https://github.com/Monta0127/hamdoku-3ds/releases/download/vX.Y.Z NOTES="更新内容" NOTES_EN="What changed"
```

## License

MIT — see [LICENSE](LICENSE).

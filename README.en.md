# Hamdoku — a hamster Queens puzzle for the Nintendo 3DS

[日本語](README.md) | English

A puzzle game you **install as a CIA** on a 3DS with custom firmware (CFW). The rules are the same as
Meowdoku / LinkedIn Queens, with hamsters. It has a built-in **auto-updater** (Ed25519-signed manifest,
SHA-256 checked) that updates the game straight from this repository's GitHub Releases.

The game itself is available in **Japanese and English**. Switch the language in **Title > Settings**.
On first launch it follows the console's language (Japanese, otherwise English). The name "Hamdoku"
is the same in every language.

## Install (players)

If your 3DS has **FBI**, you can install by scanning this QR code:

<p align="center"><img src="docs/install-qr.png" width="240" alt="QR code to install hamdoku.cia"></p>

1. On the 3DS, open **FBI → Remote Install → Scan QR Code**.
2. Scan the QR code above (show this page on a PC screen).
3. On the confirmation screen, choose **SD** as the destination and install.
4. Launch **Hamdoku** from the HOME Menu.

The QR code always points to the **latest release's `hamdoku.cia`**
(`https://github.com/Monta0127/hamdoku-3ds/releases/latest/download/hamdoku.cia`), so it never needs to be regenerated.
After that, updates arrive inside the game: **Title > Settings > Check for updates > Install**.

If the QR install fails (depends on your FBI version and network), download `hamdoku.cia` from the
[latest release](https://github.com/Monta0127/hamdoku-3ds/releases/latest), copy it to the SD card and install it with FBI
(**SD → the file → Install CIA**, destination **SD**).

`hamdoku.3dsx` also works from the Homebrew Launcher (it can check for updates but cannot install them;
installing needs the CIA version).

## Rules

- The board is n×n (5×5 to 10×10) and split into n coloured regions.
- Put **exactly one hamster in every row, every column and every coloured region.**
- Hamsters may **not touch each other, not even diagonally** (hamsters that are further apart diagonally are fine).
- Every puzzle has exactly one solution and can be solved by logic alone, with no guessing. The puzzles are
  generated and verified on a PC and bundled with the app; the app varies them by rotating / flipping the
  board and shuffling the colours (`tools/gen_bank.sh` regenerates the bank).

| Control | Action |
|---|---|
| Touch | Tap a cell: 1st tap = ×, 2nd = hamster, 3rd = clear |
| D-pad / A | Move the cursor / cycle × → hamster → clear |
| B / X | Clear / toggle × |
| Y / L / R | Hint / undo / toggle "auto ×" (faint marks on cells a hamster rules out) |
| START | Menu (pause) |

Menus (title, size, pause, settings, results) can be driven with the buttons: D-pad Up/Down (and Left/Right on the size
screen) to choose, **A** to confirm, **B** to go back. On the pause screen START / B returns to the game.

Progress is saved automatically (`sdmc:/3ds/hamdoku/save.dat`); use **Continue** to resume.

## How the auto-update works

```
launch ─► fetch update.json (HTTPS) ─► verify the Ed25519 signature ─► "NEW" badge if it is newer
                                                                │
                                       Settings: press "Install"
                                                                ▼
   stream the .cia into the 3DS installer (AM) while computing SHA-256
   commit only if size and SHA-256 match the signed manifest ─► "Restart"
```

- **Integrity**: `update.json` is signed with the developer's private key and verified with the public key
  compiled into the app (`source/pubkey.h`). If the signature or hash does not match, nothing is installed.
  Because the payload is authenticated this way, TLS certificates are not verified (TLS only adds privacy).
- **Transport**: the 3DS system HTTP module (httpc) only offers old cipher suites and cannot connect to GitHub
  (which needs modern AEAD ciphers). `source/tlsget.c` therefore talks HTTPS itself with mbedtls (TLS 1.2,
  ECDHE + AES-GCM), and falls back to httpc only if that fails. A failure shows the stage in brackets,
  e.g. `[handshake -0x7780]`.
- The startup check can be turned off in Settings. Networking runs on a worker thread, so the game never freezes.
  HOME and sleep are disabled while installing.
- AM refuses to install a CIA whose title version is not newer than the installed one (error `0xC8E083FC`,
  "already exists"), so the title version is derived from `VERSION` automatically (see below).

## Building (macOS)

You need devkitARM + libctru + citro2d/citro3d, mbedtls for the 3DS, **makerom** and **bannertool**
(the last two in `tools/bin/`).

```bash
sudo dkp-pacman -S 3ds-dev 3ds-mbedtls        # or: sh tools/build_mbedtls.sh  (pinned mbedtls 3.6.8, SHA-256 checked)
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM

make            # out/hamdoku.3dsx
make cia        # out/hamdoku.cia
make test       # host-side unit tests (no 3DS toolchain needed)
sh tests/tlsget_host.sh   # optional: run the HTTPS client against the live update.json from a PC
```

`tests/preview/run.sh` draws every screen (Japanese and English) to SVG files for a quick visual check.

## Releasing a new version

```bash
echo 1.2.1 > VERSION          # must be 1.M.P with M <= 63 and P <= 15
make release UPDATE_BASE_URL=https://github.com/Monta0127/hamdoku-3ds/releases/download/v1.2.1 \
             NOTES="更新内容" NOTES_EN="What changed"
gh release create v1.2.1 out/hamdoku.cia out/update.json --title "Hamdoku v1.2.1" --notes "What changed"
```

- `releases/latest/download/update.json` always points at the newest release, which is where the app looks.
- The CIA title version is stored as `M*1024 + P` (the current makerom ignores the "minor" bits), so
  1.2.1 → 2049; FBI therefore shows 1.2.0 as "2.0.0". `make cia` prints the stored value and refuses to build
  if the ELF does not contain the `VERSION` string.
- `NOTES` / `NOTES_EN` are the release notes shown in the app (Japanese / English UI).
- To use your own fork, change `UPDATE_MANIFEST_URL` in `source/config.h` (or build with `make UPDATE_URL=...`, or
  put the URL on one line in `sdmc:/3ds/hamdoku/update_url.txt`) and create your own signing key with
  `python3 tools/keygen.py`. **Keep `keys/update_signing.key` secret and backed up**: if it is lost, installed
  copies can no longer verify new updates.

## Repository layout

```
source/main.c       game and screens (strings use L("日本語", "English"))
source/lang.c       UI language selection
source/queens.c     rules, hints and the puzzle bank (source/puzzle_bank.h is generated by tools/gen_bank.sh)
source/updater.c    update check and streaming CIA install through AM (error texts per language)
source/tlsget.c     HTTPS client on mbedtls (to reach GitHub)
source/manifest.c   update.json parsing, signature check, version compare
source/ed25519.c, sha.c   signature verification / SHA-256, SHA-512
source/ui.c, ui_art.c     citro2d drawing, hamsters, widgets
resources/          app.rsf (CIA permissions), icon, banner (regenerate with tools/gen_assets.py)
tools/              keygen.py, make_update_json.py, patch_smdh.py, cia_info.py, build_mbedtls.sh, ...
tests/              host-side tests (make test) and the SVG screen preview
```

## Status

Verified on a real console with CFW: installing and launching the CIA, and the in-app update
(GitHub Releases → verify → install → restart). Host tests cover SHA-256/512, Ed25519 (RFC 8032 vectors and
tamper detection), manifest parsing, the Queens engine (every bundled puzzle has a unique, logically
solvable solution) and the HTTPS client against github.com. If something misbehaves on your console, please
open an issue with the screen and the message shown.

## License

MIT — see [LICENSE](LICENSE).

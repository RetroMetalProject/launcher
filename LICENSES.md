# Licences

The RMP launcher 0.9.0.8 beta, build 24adf021. Everything here not listed below is the launcher's own:
**GPL-3.0-or-later**, Copyright (c) 2026 David Crespo Tascón (`COPYING`).

| Path | Licence | Notes |
|---|---|---|
| `apps/launcher/art/rmp-logo.png`, `rmp-icon.png`, `rmp-icon-web.png` (and `build/art/rmp*.h`, made from them), `docs/images/rmp-logo.png`, `rmp-icon.png` | **Not under the GPL:** Copyright (c) 2026 David Crespo Tascón, all rights reserved | Retro Metal Project's logo and icon. They travel with the launcher's own copies, the program and this source; a modified version uses its own logo (GPLv3 §7(e)) |
| `components/rmui/fonts/` | Public domain | Made by `tools/psf2c.py` from console-setup's Terminus Bold and VGA fonts ("All console fonts are public domain by nature") |
| `components/rmnetui/web/*.woff2` | Public domain | The file server's page's web fonts, made by `tools/bitmap2woff.py` from the Terminus fonts above |
| `components/rmnetui/qrcodegen.c`, `qrcodegen.h` | MIT | Project Nayuki's QR Code generator library (github.com/nayuki/QR-Code-generator, `v1.8.0`), unchanged; its notice in each file |
| `components/rmnet/rmnet.cpp`'s `brcmf_*_le` structures | ISC (Broadcom Corporation, 2012; the notice is in the file) | The Wi-Fi chip's scan results, as Circle's `driver_circle.cpp` declares them |
| `components/rmunzip/tinfl.h` | Public domain (Rich Geldreich's unlicense statement, at the file's end) | tinfl v1.11, the inflate-only part of miniz, as PhysicsFS 3.2.0's `physfs_miniz.h` carries it; our changes marked `RASPMETAL` (`NOTICE`) |
| `components/rmhttps/rmroots.h` | Root CA certificates, published for anyone to embed | ISRG Root X1 and USERTrust ECC Certification Authority, as C strings |
| `patches/circle/` | GPL-3.0-or-later | Our changes to Circle's files (`NOTICE`) |
| `third_party/circle/` | GPL-3.0-or-later | Circle (Rene Stange), github.com/rsta2/circle; its `addon/fatfs` (FatFs by ChaN) has its own BSD-style licence, and its `boot/armstub/armstub8.S` (built into `armstub8-rpi4.bin`; Raspberry Pi (Trading) Ltd and Stephen Warren, modified for Circle) BSD-3-Clause |
| `third_party/circle/addon/wlan/` | Circle's own files GPL-3.0-or-later; the Broadcom Wi-Fi driver ported from Plan 9 (`ether4330.c` and its glue) "GNU General Public License ... version 2" (`addon/wlan/Plan9License`, UC Berkeley's release of Plan 9) | Circle's Wi-Fi add-on, distributed as part of Circle |
| `third_party/circle-stdlib/` | GPL-3.0 | circle-stdlib (Stephan Mühlstrasser), github.com/smuehlst/circle-stdlib |
| `third_party/circle-newlib/` | Its files' own, mostly BSD-style (`COPYING.NEWLIB`) | newlib for Circle, github.com/smuehlst/circle-newlib |
| `third_party/hostap/` | BSD (its `COPYING`) | hostap's WPA supplicant for Circle (github.com/rsta2/hostap), for Wi-Fi |
| `third_party/mbedtls/` | Apache-2.0 OR GPL-2.0-or-later (its `LICENSE`) | Mbed TLS (github.com/Mbed-TLS/mbedtls), compiled by `mk/mbedtls.mk` with `components/rmhttps/rmtls_config.h` |

The commits of the five third-party repositories are in `third_party.txt`.

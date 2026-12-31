# RMP launcher

The launcher of Retro Metal Project: the menu a RETROMETAL card starts with, on the Raspberry Pi 3, 4 and 5. It runs
bare metal, without Linux, on the Circle library, with HDMI or composite video. It starts the programs on the card,
downloads and updates them from the project's signed [catalog](https://github.com/RetroMetalProject/catalog), browses
the card's files, sets up pads and the network, and updates itself.

**The guide**, in English and Spanish: [retrometalproject.github.io/launcher](https://retrometalproject.github.io/launcher/)
(from `docs/`): making a card, the launcher, and the sections every app shares. A new card: the release's
`retrometal-card-<version>.zip`.

This is the source of the launcher 0.9.0.8 beta (build `24adf021`, shown in its ABOUT section).

The launcher is free software under the GNU General Public License, version 3 or (at your option) any later version
(`COPYING`). The parts that are other people's, and their licences, are listed in `LICENSES.md`; `NOTICE` dates our
changes to their code. Retro Metal Project's logo and icon (`apps/launcher/art/`) are not under the GPL (`LICENSES.md`).

## Building

On Linux, with:

- the Arm GNU Toolchain 15.2.Rel1 for `aarch64-none-elf` (from developer.arm.com), in
  `~/opt/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf` or wherever `TOOLCHAIN` says;
- `make`, `patch`, and `python3` with Pillow (for the logo; the release uses Pillow 12.1.1);
- the submodules in `third_party/`: circle-stdlib, Circle, circle-newlib, Circle's hostap and Mbed TLS, unmodified
  forks of those projects at the commits `third_party.txt` names. In a clone:

```
git submodule update --init --depth 1
```

Then:

```
./build.sh
python3 release.py
```

`build.sh` leaves in `out/` the three kernels, `kernel8.img` for the Raspberry Pi 3 Model B and B+, `kernel8-rpi4.img`
for the Raspberry Pi 4 Model B and 400 and `kernel_2712.img` for the Raspberry Pi 5, and `armstub8-rpi4.bin`, the
Pi 4's start code (Circle's `boot/armstub`). `release.py` packs them into `out/release/`, one zip for every model as
the catalog offers it, with `SHA256SUMS`. The launcher unpacks it into `LAUNCHER/A` or `LAUNCHER/B` on its card when it
updates itself, so the card starts on any of the three boards.

**Releases:** GitHub Actions builds each tag, `v<version>` (this one `v0.9.0.8-beta`), in these steps and publishes the zips.
Built with the same toolchain, in any folder without spaces in its path, the kernels are byte-identical to the
release's.

## What is where

- `apps/launcher/`: the launcher itself: its sections (APPS, CATALOG, FILES, INPUT, NETWORK, SETTINGS, ABOUT), and the
  catalog's public keys (`catalogkeys.h`);
- `components/rmcatalog/`: the catalog: its download, its signature check (ECDSA P-256), installs and updates, the
  launcher's own update;
- `components/rmhttps/`: HTTPS on Mbed TLS, with the root certificates it trusts (`rmroots.h`);
- `components/rmunzip/`: unzipping, with tinfl;
- `components/filecmd/`: File Commander, the FILES section;
- the other `components/rm*/`: the link, the card's files, settings, input, video modes, drawing, the network and its
  file server (`rmnetui/`; its browser page in `rmnetui/web/`, made into a header by `tools/web2c.py`);
- `mk/`: the make fragments; `patches/circle/`: our changes to six of Circle's files, applied to copies by `build.sh`
  (`NOTICE` dates them).

## About this repository

This is the source code of the RMP launcher, published with each release. Everything needed to build it is here. It is a personal project, and its development doesn't happen here.

- **Bug reports** are welcome in the issues. Please include the version, your Raspberry Pi model, the video output (HDMI or composite), the steps to reproduce the problem, what you expected and what happened. I may fix it later, or not at all, and I can't always answer.
- **Suggestions** are welcome too, but they are not a commitment.
- **Code contributions:** I can't accept pull requests or patches. Reviewing, testing and maintaining other people's code properly takes more time than I have. Thank you for your interest.
- **Plans:** there is no public roadmap, and there are no dates.
- **Games and ROMs:** please don't ask for them or share them in the issues.
- **Modified versions:** the GPL lets you modify and share the code, as long as you share your source too. If you publish one, please give it another name, make clear that it isn't the official version, and take care of its support. Some parts have their own terms: see [LICENSES.md](LICENSES.md).

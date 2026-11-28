<img src="docs/logo.png" width="128" align="right">

# ProjectEchelon

Splinter Cell: Double Agent, the original Xbox version, as native PS5 homebrew.
The game's own code, translated to C++ by
[SCDA-XBERecomp](https://github.com/TGP482/SCDA-XBERecomp) and compiled for the
console. Not an emulator.

You build it yourself from your own copy of the game. Nothing of the game is in this
repo.

> Not playable yet. The eboot now has upstream's renderer on vkd3d, with sound and the
> DualSense, but it hasn't been run on a console. Expect it to fall over.

## What you need

- A PS5 that runs homebrew (made against 13.60), with ShadowMountPlus and an FTP server
- Your own `default.xbe` and game files, the release SCDA-XBERecomp supports
- Linux or WSL (Ubuntu 24.04) with clang 18, cmake and ninja, to build

## Build

PS5_Vulkan, its SDK and RADV go in `~/work` once:

```sh
cd ~/work
git clone https://github.com/mihawk-99/PS5_Vulkan
git clone https://github.com/mihawk-99/PS5_PayloadSDK
git clone https://github.com/mihawk-99/PS5_Mesa
cd PS5_Vulkan && bash tools/setup-native-dependencies.sh && bash tools/build-radv.sh release
```

Then:

```sh
git clone --recursive https://github.com/actuallyssstaris/scda-ps5 && cd scda-ps5
ps5/tools/patch.sh
ps5/tools/recomp.sh /path/to/default.xbe
ps5/tools/build.sh
```

`dist/PPSA70741` is the title.

The recompile happens here and not on the console: the PC version compiles the
game's code at first launch, a PS5 title can't.

## On the console

Copy `dist/PPSA70741` to `/data/homebrew/PPSA70741/` over FTP. Everything else
lives in `/data/echelon`:

```
/data/echelon/
├── game/         default.xbe and the Default, Media and adv folders from your disc
├── hdd/          the Xbox hard disk: saves and profiles, made on first run
├── shadercache/  compiled shaders, so the second run doesn't stutter
├── scda.toml     settings, as upstream's
└── logs/echelon.log
```

Gyro aiming is in the options as on PC. It reads the DualSense's own sensors;
calibrate it from the menu with the pad lying still.

## Notes

- Graphics stay upstream's Direct3D 12 renderer, run through vkd3d on RADV, the way
  [PS5_MarioGalaxy](https://github.com/griches/PS5_MarioGalaxy) does it.
- Versus mode, voice chat and Xbox Live aren't coming.
- Upstream is a pinned submodule; the few changes to its files are in
  `ps5/patches/scda.patch`.

## Credits

SCDA-XBERecomp by TGP482 and Joshhhuaaa. PS5_Vulkan, PS5_Mesa and the SDK fork by
Mihawk. vkd3d by the Wine project. The vkd3d setup and the VK_KHR_display swap chain
follow griches' PS5_MarioGalaxy.

GPL-3.0. Splinter Cell belongs to Ubisoft, who have nothing to do with this.

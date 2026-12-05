# EarthBound for AuroraOS

Native AuroraOS C-app platform layer for the EarthBound C reimplementation.
This is not an EasyRPG project and does not use Horizon homebrew APIs.

## Initial port layer

- Draws the native 256x224 SNES image 1:1, centred on AuroraOS's 400x240 top
  screen. Pixels are written directly to Aurora's column-major BGR framebuffer.
- Maps the 3DS D-pad, A/B/X/Y, L/R, Start and Select to the original SNES pad.
  Circle-pad directions are accepted as additional D-pad input.
- Uses AuroraOS's monotonic microsecond clock for frame pacing.
- Stores the game's 8 KB battery-SRAM image in the app's own data directory.
- Keeps debug dumps disabled on-device.

## Build

The native app build script joins the game's asset pipeline to AuroraOS's C
app compiler. On a build computer, install Python 3.10+, devkitARM (with
arm-none-eabi-gcc and arm-none-eabi-objcopy on PATH), and clone AuroraOS.

Then run from this repository:

    python port/aurora/build.py --rom /path/to/earthbound.sfc --aurora-root /path/to/AuroraOS

The ROM is read by ebtools to extract the game's assets; it is not copied into
the app. The result is an AURC app for SD:/Aurora/Apps/C/EarthBound.bin.
Python and devkitARM are build-computer requirements only, not requirements on
the 3DS.

## Sound limitation

The initial target is a bootable, playable baseline without sound. AuroraOS
SDK 1.7 has WAV playback but no streaming PCM callback. EarthBound generates
continuous SPC700/DSP audio, so the WAV API is not a correct substitute.
Audio needs a proper streaming path before it can be enabled.

## Validation status

The platform layer and build script have been added on the auroraos-native-port
branch. The app has not yet been compiled or tested on hardware. A successful
build still depends on the user's own EarthBound ROM and an installed AuroraOS
SDK/toolchain. Old 3DS performance must be measured on the actual console.

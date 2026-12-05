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

## Sound limitation

The initial target is a bootable, playable baseline without sound. AuroraOS
SDK 1.7 has WAV playback but no streaming PCM callback. EarthBound generates
continuous SPC700/DSP audio, so the WAV API is not a correct substitute.
Audio needs a proper streaming path before it can be enabled.

## Build requirements

The port must be packaged as an AURC app for SD:/Aurora/Apps/C/. It also needs
the game's generated embedded asset sources, produced by ebtools from a
legally obtained EarthBound ROM. The ROM itself is not included.

The SDK compiler and the game's asset-generation steps still need to be joined
into one reproducible build command. A completed .bin must be tested on an
actual Old 3DS running AuroraOS before it can be called working.

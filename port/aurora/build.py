#!/usr/bin/env python3
"""Build the EarthBound C port as a native AuroraOS AURC app.

The ROM is read only by ebtools to extract assets; it is never copied into
the resulting app. The AuroraOS source checkout is used for sdk/aurcc.py.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import sysconfig
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src"
BUILD = ROOT / "build" / "aurora"
TAMP = SRC / "vendor" / "tamp" / "tamp" / "_c_src"


EXCLUDES = [
    "overworld_sprites/gfx/*", "US/overworld_sprites/gfx/*",
    "psianims/arrangements/*.arr.lzhal",
]
for family in ("maps/arrangements", "maps/gfx", "maps/anim_gfx",
               "maps/anim_pal", "battle_sprites"):
    EXCLUDES += [f"{family}/*.lzhal", f"US/{family}/*.lzhal"]
EXCLUDES += [
    "data/EEVENT*.bin", "data/EBATTLE*.bin", "data/EGOODS*.bin",
    "data/ESYSTEM.bin", "data/EGLOBAL.bin", "data/EHINT.bin",
    "data/ENEWS.bin", "data/ESHOP*.bin", "data/EEXPL*.bin",
    "data/EBGMESS.bin", "data/EDEBUG.bin", "data/KEYBOARD.bin",
    "data/DEBUG_TEXT.bin", "data/DOOR_SCRIPTS.bin",
    "data/UNKNOWN_EFA2FA.bin", "data/E0[1-9]*.bin",
    "data/E1[0-9]*.bin", "dialogue/addr_remap.bin",
    "data/compressed_text_data.bin", "data/compressed_text_ptrs.bin",
]


def run(args: list[str], *, cwd: Path = ROOT) -> None:
    print("+", " ".join(str(a) for a in args), flush=True)
    subprocess.run([str(a) for a in args], cwd=cwd, check=True)


def ebtools_command() -> str:
    found = shutil.which("ebtools")
    if found:
        return found
    scripts = Path(sysconfig.get_path("scripts"))
    for name in ("ebtools", "ebtools.exe"):
        candidate = scripts / name
        if candidate.exists():
            return str(candidate)
    raise RuntimeError("ebtools was not installed; run: python -m pip install -e .")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--rom", required=True, type=Path,
                        help="your legally obtained US EarthBound ROM")
    parser.add_argument("--aurora-root", required=True, type=Path,
                        help="local TeamAuroraOS/AuroraOS checkout")
    parser.add_argument("-o", "--output", type=Path,
                        default=BUILD / "EarthBound.bin")
    parser.add_argument("--rebuild-runtime", action="store_true")
    args = parser.parse_args()

    rom = args.rom.resolve()
    aurora = args.aurora_root.resolve()
    aurcc = aurora / "sdk" / "aurcc.py"
    if not rom.is_file():
        parser.error(f"ROM not found: {rom}")
    if not aurcc.is_file():
        parser.error(f"AuroraOS SDK not found at {aurcc}")
    if not shutil.which("arm-none-eabi-gcc") or not shutil.which("arm-none-eabi-objcopy"):
        parser.error("devkitARM is required (arm-none-eabi-gcc and objcopy on PATH)")

    # Initialise the one source submodule used by the game library.
    if not (TAMP / "tamp" / "compressor.c").is_file():
        run(["git", "submodule", "update", "--init", "src/vendor/tamp"])

    # Install the repository's ROM/asset tools into the active host Python.
    try:
        import ebtools  # noqa: F401
    except ImportError:
        run([sys.executable, "-m", "pip", "install", "-e", str(ROOT)])

    eb = ebtools_command()
    BUILD.mkdir(parents=True, exist_ok=True)
    packed = BUILD / "packed_assets"
    generated = BUILD / "generated"
    generated.mkdir(parents=True, exist_ok=True)
    bin_dir = ROOT / "asm" / "bin"
    manifest = bin_dir / "assets.manifest"

    # Extract only from the user's ROM; the ROM is not an app asset.
    run([eb, "extract", str(ROOT / "earthbound.yml"), str(rom)])
    run([eb, "pack-all", str(SRC / "assets"), str(packed),
         "-b", str(bin_dir), "-y", str(ROOT / "earthbound.yml"),
         "-c", str(ROOT / "commondefs.yml")])

    embed = [eb, "embed-registry", str(manifest), str(bin_dir),
             str(generated), str(SRC / "vendor" / "incbin"),
             "--custom-dir", str(packed), "--locale", "US"]
    for pattern in EXCLUDES:
        embed += ["--exclude", pattern]
    run(embed)

    run([eb, "generate", "items-header",
         str(SRC / "assets" / "items" / "items.json"),
         str(generated / "items_generated.h")])
    run([eb, "generate", "music-header",
         str(SRC / "assets" / "music_tracks.json"),
         str(generated / "music_generated.h")])

    sources = [
        ROOT / "port" / "aurora",
        SRC / "core", SRC / "entity", SRC / "game", SRC / "intro",
        SRC / "platform", SRC / "snes", SRC / "data",
        # Only the SPC700/APU/DSP engine is needed for audio.  Exclude
        # lakesnes PPU/CPU sources: this port has its own PPU implementation.
        SRC / "vendor" / "lakesnes" / "snes" / "apu.c",
        SRC / "vendor" / "lakesnes" / "snes" / "dsp.c",
        SRC / "vendor" / "lakesnes" / "snes" / "spc.c",
        SRC / "vendor" / "lakesnes" / "snes" / "statehandler.c",
        SRC / "game_main.c", generated / "embedded_assets_array.c",
        TAMP / "tamp" / "common.c",
        TAMP / "tamp" / "compressor.c",
        TAMP / "tamp" / "decompressor.c",
    ]
    includes = [
        SRC, SRC / "include", SRC / "vendor" / "incbin",
        SRC / "vendor" / "tamp" / "tamp" / "_c_src",
        SRC / "vendor" / "lakesnes" / "snes",
        aurora / "include",
        aurora / "sdk" / "include",
        aurora / "sdk" / "runtime",
        generated,
    ]
    # This target is a dual-core ARM11-class handheld with a very small
    # instruction/data cache. Use whole-program optimization so the compiler
    # can inline hot PPU/platform call paths across translation units and
    # discard unused code before the final link.
    #
    # -O3 applies the compiler's strongest supported speed optimization to
    # the complete app. aurcc owns the toolchain flags; raw GCC linker options
    # are not accepted by its build subcommand.
    cmd = [sys.executable, str(aurcc), "build", *map(str, sources),
           "-o", str(args.output.resolve()), "-O", "3"]
    for include in includes:
        cmd += ["-I", str(include)]
    defines = ["USA=1", "EB_EMBEDDED=1", "EB_MAX_FRAME_SKIP=30",
               "EB_PPU_FORCE_SPEED_OPT=1", "EB_PPU_BG_ROW_CACHE=1",
               "EB_PPU_OBJ_BUCKET=1", "EB_PPU_TILE_CACHE_BITS=9",
               "EB_ENABLE_AUDIO=1", "EB_AURORA_AUDIO=1",
               "EB_VIEWPORT_WIDTH=400", "EB_VIEWPORT_HEIGHT=240",
               "EB_AURORA_FULLSCREEN=1"]
    # Profiling wraps hot renderer phases in timer reads and periodically prints
    # counters. Keep it opt-in so ordinary game builds do not pay that cost.
    if os.environ.get("EB_PPU_PROFILE") == "1":
        defines.append("EB_PPU_PROFILE=1")
    for define in defines:
        cmd += ["-D", define]
    if args.rebuild_runtime:
        cmd.append("--rebuild")
    cmd.append("-v")
    run(cmd, cwd=aurora)
    print(f"\nBuilt AuroraOS app: {args.output.resolve()}")
    print("Copy it to SD:/Aurora/Apps/C/EarthBound.bin")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.CalledProcessError as exc:
        print(f"Build step failed with exit code {exc.returncode}", file=sys.stderr)
        raise SystemExit(exc.returncode)

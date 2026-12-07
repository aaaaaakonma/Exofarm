#!/usr/bin/env python3
"""
tools/export_orogeny_npz.py
Export pre-eroded (raw tectonic orogeny) heightmaps from the ExoFarm C++ engine
into a clean float64 .npz bundle for standalone eroder testing.

Contents of the exported .npz (all float64):
  - elevation    : (height, width) float64, meters (raw pre-eroded tectonic orogeny)
  - cell_spacing : () float64, meters per grid cell
  - sea_level    : () float64, meters
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

import numpy as np


REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CONFIG_PATH = REPO_ROOT / "world_3d_config.json"


# Mapping from (JSON key, CLI flag) -> C++ export_raw_orogeny flag
CONFIG_TO_CPP_FLAG: list[tuple[str, str, str, Any]] = [
    ("seed", "--seed", "int", None),
    ("map_width", "--width", "int", None),
    ("map_height", "--height", "int", None),
    ("cell_size", "--cell-size", "float", None),
    ("num_plates", "--num-plates", "int", None),
    ("num_fine_plates", "--num-fine-plates", "int", None),
    ("continent_chance", "--continent-chance", "float", None),
    ("island_arc_chance", "--island-arc-chance", "float", None),
    ("center_bias", "--center-bias", "float", None),
    ("velocity_min", "--velocity-min", "float", None),
    ("velocity_max", "--velocity-max", "float", None),
    ("warp_scale", "--warp-scale", "float", None),
    ("warp_frequency", "--warp-frequency", "int", None),
    ("collision_uplift", "--collision-uplift", "float", None),
    ("subduction_arc", "--subduction-arc", "float", None),
    ("subduction_trench", "--subduction-trench", "float", None),
    ("fold_belt_width", "--fold-belt-width", "float", None),
    ("rift_graben", "--rift-graben", "float", None),
    ("rift_shoulder", "--rift-shoulder", "float", None),
    ("continental_base_elevation", "--continental-base", "float", None),
    ("oceanic_base_elevation", "--oceanic-base", "float", None),
    ("island_arc_base_elevation", "--island-arc-base", "float", None),
    ("coastal_boundary_elevation", "--coastal-boundary", "float", None),
    ("shelf_width", "--shelf-width", "float", None),
    ("shelf_depth", "--shelf-depth", "float", None),
    ("margin_fraction", "--margin-fraction", "float", None),
    ("sea_floor_elevation", "--sea-floor", "float", None),
    ("detail_noise_scale", "--detail-noise-scale", "float", None),
    ("noise_octaves", "--noise-octaves", "int", None),
]


def default_binary_path() -> Path:
    exe = "export_raw_orogeny.exe" if platform.system() == "Windows" else "export_raw_orogeny"
    return REPO_ROOT / "bin" / exe


def ensure_binary(bin_path: Path, rebuild: bool = False) -> Path:
    if bin_path.exists() and not rebuild:
        return bin_path

    plat = "windows" if platform.system() == "Windows" else platform.system().lower()
    cmd = ["scons", f"platform={plat}", "export_orogeny"]
    print(f"[build] Running {' '.join(cmd)} in {REPO_ROOT} ...")
    subprocess.run(cmd, cwd=str(REPO_ROOT), check=True)
    if not bin_path.exists():
        raise FileNotFoundError(f"Expected binary was not produced at {bin_path}")
    return bin_path


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Export pre-eroded raw ExoFarm tectonic orogeny to a float64 .npz file."
    )
    parser.add_argument(
        "-o", "--out",
        type=Path,
        default=REPO_ROOT / "orogeny_raw.npz",
        help="Output .npz file path (default: ./orogeny_raw.npz)",
    )
    parser.add_argument(
        "--config",
        type=Path,
        default=DEFAULT_CONFIG_PATH if DEFAULT_CONFIG_PATH.exists() else None,
        help="JSON config file (defaults to world_3d_config.json if present)",
    )
    parser.add_argument(
        "--no-config",
        action="store_true",
        help="Ignore world_3d_config.json and use C++ ContinuousTectonicHeightmap defaults",
    )
    parser.add_argument("--seed", type=int, default=None, help="Override random seed")
    parser.add_argument("--width", type=int, default=None, help="Override grid width (cells)")
    parser.add_argument("--height", type=int, default=None, help="Override grid height (cells)")
    parser.add_argument("--cell-size", type=float, default=None, help="Override cell spacing (meters)")
    parser.add_argument(
        "--sea-level",
        type=float,
        default=None,
        help="Sea level in meters (default: 0.0, matching C++ tectonic/erosion datum)",
    )
    parser.add_argument(
        "--use-config-sea-level",
        action="store_true",
        help="Use sea_level_offset from JSON config as sea_level when --sea-level is not given",
    )
    parser.add_argument("--num-plates", type=int, default=None, help="Override coarse plate count")
    parser.add_argument("--num-fine-plates", type=int, default=None, help="Override fine plate count")
    parser.add_argument("--center-bias", type=float, default=None, help="Override velocity center bias")
    parser.add_argument("--warp-scale", type=float, default=None, help="Override domain warp scale (m)")
    parser.add_argument("--fold-belt-width", type=float, default=None, help="Override fold belt width (m)")
    parser.add_argument("--collision-uplift", type=float, default=None, help="Override collision uplift (m)")
    parser.add_argument("--rift-graben", type=float, default=None, help="Override rift graben depth (m)")
    parser.add_argument("--rift-shoulder", type=float, default=None, help="Override rift shoulder height (m)")
    parser.add_argument("--continental-base", type=float, default=None, help="Override continental base elev (m)")
    parser.add_argument("--margin-fraction", type=float, default=None, help="Override perimeter margin fraction")
    parser.add_argument("--detail-noise-scale", type=float, default=None, help="Override detail noise scale (m)")
    parser.add_argument("--noise-octaves", type=int, default=None, help="Override detail noise octaves")
    parser.add_argument("--bin", type=Path, default=None, help="Path to export_raw_orogeny binary")
    parser.add_argument("--rebuild", action="store_true", help="Force rebuild of C++ exporter binary")
    parser.add_argument("--compressed", action="store_true", help="Write compressed .npz (np.savez_compressed)")
    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()

    cfg: dict[str, Any] = {}
    if not args.no_config and args.config is not None:
        with open(args.config, "r", encoding="utf-8") as f:
            cfg = json.load(f)
        print(f"[config] Loaded {args.config}")

    # Apply explicit CLI overrides onto config dict
    cli_overrides = {
        "seed": args.seed,
        "map_width": args.width,
        "map_height": args.height,
        "cell_size": args.cell_size,
        "num_plates": args.num_plates,
        "num_fine_plates": args.num_fine_plates,
        "center_bias": args.center_bias,
        "warp_scale": args.warp_scale,
        "fold_belt_width": args.fold_belt_width,
        "collision_uplift": args.collision_uplift,
        "rift_graben": args.rift_graben,
        "rift_shoulder": args.rift_shoulder,
        "continental_base_elevation": args.continental_base,
        "margin_fraction": args.margin_fraction,
        "detail_noise_scale": args.detail_noise_scale,
        "noise_octaves": args.noise_octaves,
    }
    for k, v in cli_overrides.items():
        if v is not None:
            cfg[k] = v

    width = int(cfg.get("map_width", 512))
    height = int(cfg.get("map_height", 512))
    cell_spacing = float(cfg.get("cell_size", 2.0))

    if args.sea_level is not None:
        sea_level = float(args.sea_level)
    elif args.use_config_sea_level and "sea_level_offset" in cfg:
        sea_level = float(cfg["sea_level_offset"])
    else:
        sea_level = 0.0

    bin_path = ensure_binary(args.bin or default_binary_path(), rebuild=args.rebuild)

    with tempfile.TemporaryDirectory() as tmpdir:
        raw_path = Path(tmpdir) / "orogeny_raw.i32"
        cmd = [str(bin_path), "--out", str(raw_path)]
        for json_key, cpp_flag, kind, _ in CONFIG_TO_CPP_FLAG:
            if json_key in cfg and cfg[json_key] is not None:
                val = int(cfg[json_key]) if kind == "int" else float(cfg[json_key])
                cmd.extend([cpp_flag, str(val)])

        subprocess.run(cmd, cwd=str(REPO_ROOT), check=True)

        raw_i32 = np.fromfile(raw_path, dtype=np.dtype("<i4"))
        expected = width * height
        if raw_i32.size != expected:
            raise RuntimeError(
                f"Expected {expected} int32 samples ({width}x{height}), got {raw_i32.size}"
            )

        # Exact conversion from 16.16 fixed-point meters to IEEE-754 float64 meters
        elevation = (raw_i32.astype(np.float64) / 65536.0).reshape((height, width))

    out_path = args.out
    out_path.parent.mkdir(parents=True, exist_ok=True)
    save_fn = np.savez_compressed if args.compressed else np.savez
    save_fn(
        out_path,
        elevation=np.ascontiguousarray(elevation, dtype=np.float64),
        cell_spacing=np.float64(cell_spacing),
        sea_level=np.float64(sea_level),
    )

    land_pct = 100.0 * float(np.mean(elevation > sea_level))
    print(f"[export] Wrote {out_path}")
    print(f"  elevation   : shape={elevation.shape}, dtype={elevation.dtype}, "
          f"min={elevation.min():.4f} m, max={elevation.max():.4f} m, mean={elevation.mean():.4f} m")
    print(f"  cell_spacing: {cell_spacing:.6g} m (dtype=float64)")
    print(f"  sea_level   : {sea_level:.6g} m (dtype=float64, land={land_pct:.2f}%)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Decode native pre-flip readbacks and compare matched, unscaled frames."""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from PIL import Image

REGIONS = {
    "frame": (0, 0, 640, 480),
    "timer": (185, 0, 347, 42),
    "hud": (0, 0, 640, 70),
    "sky": (120, 75, 460, 180),
    "track": (0, 180, 532, 440),
    "map": (532, 318, 640, 453),
    "mirror": (486, 40, 636, 110),
    "left_lane": (0, 335, 240, 435),
    "gauges": (0, 0, 465, 65),
}


def decode(folder, name, verify_saved=False):
    folder = Path(folder)
    if (folder / "NFS2SE").is_dir():
        folder /= "NFS2SE"
    log = (folder / "CIFLOG.TXT").read_text(encoding="ascii", errors="replace")
    if "rgb565=" not in log:
        raise ValueError(f"missing framebuffer format in {folder}")
    green = 6 if "rgb565=1" in log else 5
    raw = np.fromfile(folder / (name + ".RAW"), dtype="<u2").reshape(480, 640)
    rgb = np.stack([((raw >> shift) & mask) * 255 // mask
                    for shift, mask in [(green+5, 31), (5, (1<<green)-1), (0, 31)]], axis=2)
    rgb = rgb.astype(np.uint8)
    preview = folder / (name + ".png")
    if verify_saved:
        with Image.open(preview) as image:
            if not np.array_equal(np.asarray(image.convert("RGB")), rgb):
                raise ValueError(f"{preview} differs from its raw framebuffer")
    else:
        Image.fromarray(rgb).save(preview)
    return rgb


def metrics(a, b):
    err = np.abs(a.astype(np.int16) - b.astype(np.int16))
    out = {}
    for label, (x, y, x2, y2) in REGIONS.items():
        region = err[y:y2, x:x2]
        peak = region.max(axis=2)
        out[label] = {
            "mae": round(float(region.mean()), 4),
            "p95_peak": int(np.percentile(peak, 95)),
            "pct_over_32": round(float(100*(peak > 32).mean()), 3),
        }
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path)
    parser.add_argument("--ref", type=Path)
    parser.add_argument("--frames", nargs="+", default=["GRID", "MIRROR"])
    parser.add_argument("--check", action="store_true",
                        help="require matching reference packets and enforce scene limits")
    parser.add_argument("--verify-saved", action="store_true",
                        help="compare existing PNG files and scores without writing any files")
    parser.add_argument("--track", choices=["proving", "outback"], default="proving")
    parser.add_argument("--sky", action="store_true", help="apply the optional Outback sky fog bounds")
    parser.add_argument("--primary", type=Path,
                        help="also verify a standalone DLL's RGB565 front buffer against this test")
    args = parser.parse_args()
    if args.sky and (not args.check or args.track != "outback"):
        parser.error("--sky requires --check --track outback")
    failures = []
    if args.check:
        if not args.ref:
            parser.error("--check requires --ref")
        limits = json.loads((Path(__file__).parent.parent / "tests" / (args.track+".json")).read_text())
        args.frames = list(limits)
        if (args.test / "NFS2SE" / "CIFRUN.TXT").read_text().strip() != "PASS":
            failures.append("guest replay did not pass")
    if args.primary:
        if not args.check:
            parser.error("--primary requires --check")
        base = args.primary / "NFS2SE"
        log = (base / "CIFLOG.TXT").read_text()
        if (base / "CIFRUN.TXT").read_text().strip() != "PASS":
            failures.append("DLL replay did not pass")
    results = {}
    for name in args.frames:
        rgb = decode(args.test, name, args.verify_saved)
        if args.ref:
            row = metrics(rgb, decode(args.ref, name, args.verify_saved))
            print(name, "RGB mean absolute error", {k:v["mae"] for k,v in row.items()})
            results[name] = row
            if args.check:
                limit = limits[name]
                if args.primary:
                    if name + " front=back rgb565=1" not in log:
                        failures.append(f"{name} missing presentation check")
                    raw = np.fromfile(args.test / "NFS2SE" / (name+".RAW"), dtype="<u2")
                    if "rgb565=0" in (args.test / "NFS2SE" / "CIFLOG.TXT").read_text():
                        raw = ((raw & 0x7fe0) << 1) | ((raw >> 4) & 32) | (raw & 31)
                    primary = np.fromfile(base / (name+".RAW"), dtype="<u2")
                    if not np.array_equal(primary, raw):
                        failures.append(f"{name} standalone DLL pixels differ")
                for folder in [args.ref, args.test]:
                    packet = folder / "NFS2SE" / (name + ".PKT")
                    if hashlib.sha256(packet.read_bytes()).hexdigest() != limit["sha256"]:
                        failures.append(f"{name} packet mismatch in {folder}")
                if args.primary and hashlib.sha256((base / (name + ".PKT")).read_bytes()).hexdigest() != limit["sha256"]:
                    failures.append(f"{name} standalone DLL packet mismatch")
                if args.sky and "sky" in limit:
                    limit = limit["sky"]
                for region, bound in limit["max_mae"].items():
                    if row[region]["mae"] > bound:
                        failures.append(f"{name} {region} mean error above {bound}")
                if row["frame"]["pct_over_32"] > limit["max_pct_over_32"]:
                    failures.append(f"{name} too many pixels with channel error over 32")
        else:
            print(name, "non-black pixels", np.count_nonzero(rgb.any(axis=2)))
    if results and args.verify_saved:
        saved = json.loads((args.test / "comparison.json").read_text())
        for name, row in results.items():
            if saved.get(name) != row:
                failures.append(f"{name} saved comparison differs from raw framebuffer scores")
    elif results:
        (args.test / "comparison.json").write_text(json.dumps(results, indent=2) + "\n")
    if failures:
        raise SystemExit("\n".join(failures))
    if args.check:
        print(f"PASS: {len(results)} matched packet hashes, guest status, frame and region error bounds")
        if args.primary:
            print("PASS: all standalone DLL primary images match after RGB565 conversion")


if __name__ == "__main__":
    main()

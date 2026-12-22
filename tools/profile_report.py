"""Summarise opt-in NFS2CIF timing CSV files using the Windows 98 clock."""
import argparse
import csv
import json
import math
import re
from pathlib import Path

def summary(path):
    with path.open("r", encoding="ascii", newline="") as stream:
        header = stream.readline().strip()
        if not header.startswith("# ATI3DCIF="):
            raise ValueError("expected an NCF timing file")
        rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(stream)]
    count = re.search(r"(?:^| )frames=(\d+)(?: |$)", header)
    if not rows or not count or int(count[1]) != len(rows):
        raise ValueError("incomplete capture")
    if rows[0]["frame"] != 1 or any(b["frame"] != a["frame"] + 1 for a, b in zip(rows, rows[1:])):
        raise ValueError("missing frame indices")
    out = {"device": header[2:], "frames": len(rows),
           "failures": sum(1 for r in rows if not r["ok"]),
           "dropped": sum(r["drops"] for r in rows)}
    for name in ["errors", "restores", "other", "reduced", "uploads", "evictions"]:
        out[name] = max(r[name] for r in rows)
    if "vq_fallbacks" in rows[0]:
        out["vq_fallbacks"] = max(r["vq_fallbacks"] for r in rows)
        out["max_visible_vq"] = max(r["vq_used"] for r in rows)
        out["max_resident_vq_bytes"] = max(r["vq_bytes"] for r in rows)
    for phase, name in enumerate(["frontend", "track", "rear_view"]):
        # A loading interval belongs to neither side of a phase change.
        clean = [b for a, b in zip(rows, rows[1:]) if a["phase"] == b["phase"] == phase
                 and b["period_us"] > 0 and a["ok"] and b["ok"]]
        if not clean:
            continue
        periods = sorted(r["period_us"] for r in clean)
        out[name] = {
            "intervals": len(clean),
            "fps": round(1e6*len(clean)/sum(periods), 2),
            "p50_ms": round(periods[math.ceil(len(clean)*.50)-1]/1000, 2),
            "p95_ms": round(periods[math.ceil(len(clean)*.95)-1]/1000, 2),
            "worst_ms": round(periods[-1]/1000, 2),
            "mean_submit_ms": round(sum(r["submit_us"] for r in clean)/len(clean)/1000, 2),
            "max_visible_bytes": max(r["visible"] for r in clean),
            "max_resident_bytes": max(r["used"] for r in clean),
            "max_resident_ci8": max(r["ci8"] for r in clean)
        }
        if "passes" in clean[0]:
            single = [r for r in clean if r["passes"] == 1]
            if single:
                # Includes the game, Glide calls and any OS scheduling delay.
                out[name]["mean_outside_submit_ms"] = round(
                    sum(r["period_us"] - r["submit_us"] for r in single) / len(single) / 1000, 3)
        for field in ("prepare_us", "clear_us", "lock_us", "setup_us", "draw_us",
                      "end_us", "present_us", "texture_switches", "state_calls",
                      "draw_calls", "merged_batches", "passes", "color_clears",
                      "mirror_triangles", "lines_skipped"):
            if field in clean[0]:
                out[name]["mean_" + field] = round(sum(r[field] for r in clean)/len(clean), 2)
    return out

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--check", action="store_true", help="require clean game drawing with a rear view")
    args = parser.parse_args()
    report = summary(args.csv)
    print(json.dumps(report, indent=2))
    if args.check and ("capped=0" not in report["device"].split() or "rear_view" not in report or any(report[k] for k in
                       ["failures", "dropped", "errors", "other", "reduced"])):
        raise SystemExit("incomplete or capped run, missing rear view, or renderer error")

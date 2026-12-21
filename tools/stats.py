"""Summarise bounded Windows 98 retail samples in guest time."""
import json
import sys
from pathlib import Path
import numpy as np


def summary(folder):
    data = np.genfromtxt(folder / "NFS2SE" / "STATS.CSV", delimiter=",",
                         names=True, dtype=np.int64, ndmin=1)
    captures = data["capture"]
    good = (captures == 0) & (np.roll(captures, 1) == 0) & (data["period_us"] > 0)
    running = np.maximum.accumulate(captures >= 3)
    output = {}
    for name, mask in [("approach", ~running), ("behind_car", running),
                       ("second_half", np.maximum.accumulate(captures >= 4))]:
        part = data[mask]
        clean = data[mask & good]
        if len(clean) < 2:
            continue
        us = clean["period_us"]
        ms = int(part["guest_ms"][-1] - part["guest_ms"][0])
        output[name] = {
            "measured_frames": len(clean), "span_ms": ms,
            "fps": round(1e6 / float(us.mean()), 2),
            "fps_including_readback": round((len(part)-1)*1000/max(1,ms), 2),
            "p50_ms": round(float(np.median(us)) / 1000, 2),
            "p95_ms": round(float(np.percentile(us, 95)) / 1000, 2),
            "worst_ms": round(float(us.max()) / 1000, 2),
            "submit_avg_ms": round(float(clean["submit_us"].mean()) / 1000, 2),
            "max_visible": int(part["visible"].max()),
            "max_used": int(part["used"].max()),
            "max_maps": int(part["maps"].max()),
            "avg_batches": int(clean["batches"].mean()),
        }
        for k in ["uploads","evict","hits","misses","palette_hits"]:
            output[name][k] = int(part[k][-1] - part[k][0])
    output["all"] = {"frames": len(data), "drops": int(data["drops"].sum())}
    for k in ["errors", "restores","reduced","system_bytes","other"]:
        output["all"][k] = int(data[k].max())
    if (folder / "wall.csv").exists():
        stamps = np.genfromtxt(folder / "wall.csv", delimiter=",", names=True,
                               dtype=np.int64, ndmin=1)
        marks = {int(row["marker"]): row for row in stamps}
        if 3 in marks and 5 in marks:
            a, b = marks[3], marks[5]
            frames = int(b["swap"] - a["swap"])
            wall = int(b["host_ms"] - a["host_ms"])
            guest = int(b["guest_ms"] - a["guest_ms"])
            if frames > 0 and wall > 0 and guest > 0:
                output["behind_car_clock"] = {
                    "swaps": frames, "host_ms": wall, "guest_ms": guest,
                    "wall_fps_including_readback": round(1000*frames/wall, 2),
                    "guest_time_per_wall_second": round(guest/wall, 3),
                }
    return output


if __name__ == "__main__":
    for test in sys.argv[1:]:
        path = Path(test)
        result = summary(path)
        (path / "stats.json").write_text(json.dumps(result, indent=2) + "\n")
        for phase, stats in result.items():
            print(phase, stats)

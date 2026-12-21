"""Build an offline comparison from a private set of matched captures."""
import argparse
import base64
import json
from pathlib import Path

import numpy as np
from PIL import Image

SCENES = {
    "GRID": ("Opening camera", "Check the timer panel, distant pit buildings, bridge and flags."),
    "MIRROR": ("Starting grid", "Check the car silhouettes and the separate depth clear in the rear-view mirror."),
    "ACTIVE": ("Tyre smoke", "At an indicated 40, compare spray, skid marks and the fading smoke in the mirror."),
    "PLAY": ("Wet straight", "At an indicated 116, compare the rain, tree edges, road markings and course map."),
}
OUTBACK = {
    "MENU": ("Main menu", "Check the type, pointer, car logo and highlights on the right."),
    "GRID": ("Harbour", "Look at the cloud layers, ferry, roadside trees and distant hills. The road ends at the same place on the Voodoo."),
    "MIRROR": ("Starting grid", "Check the brake lights and the reflections in the mirror under the bridge."),
    "ACTIVE": ("Launch", "At an indicated 40, compare the smoke in the mirror, the road markings and the bridge arches."),
    "PLAY": ("Bridge", "At an indicated 132, check the distant trees, the rival car and the shadows under the towers."),
}

# Native framebuffer coordinates. The right and bottom edges are excluded.
HARBOUR = {
    "Clouds": (125, 75, 520, 200),
    "Grass": (151, 376, 185, 457),
    "Tree": (24, 351, 105, 439),
    "Ferry": (51, 270, 163, 308),
}


def details(name, outback, sources):
    if name == "MENU":
        patches = {"Logo": (7, 16, 214, 101), "Pointer": (90, 130, 193, 165),
                   "Car": (510, 410, 635, 453)}
    elif name == "GRID":
        patches = HARBOUR.copy() if outback else {
            "Flags": (248, 201, 360, 276), "Pit building": (400, 173, 595, 318),
            "Grass": (392, 331, 498, 376)}
    else:
        patches = {"Rear-view mirror": (486, 40, 636, 110),
                   "Road markings": (0, 335, 240, 435),
                   "Car": (247, 289, 407, 395), "Map": (533, 319, 638, 453)}
    if name != "MENU":
        patches.update({"Gauges": (0, 0, 176, 72), "Timer": (189, 0, 340, 37)})
    planes = {}
    for label, folder in sources.items():
        with Image.open(folder / "NFS2SE" / (name + ".png")) as frame:
            if frame.size != (640, 480):
                raise ValueError(f"unexpected framebuffer dimensions in {folder}")
            planes[label] = np.asarray(frame.convert("RGB")) @ np.array([.2126, .7152, .0722])
    rows = []
    for title, (x, y, x2, y2) in patches.items():
        row = dict(title=title, rect=[x, y, x2 - x, y2 - y])
        for label, plane in planes.items():
            sample = plane[y:y2, x:x2]
            lo, hi = np.percentile(sample, [5, 95])
            row[label] = dict(mean=round(float(sample.mean()), 3), span=round(float(hi - lo), 3))
        rows.append(row)
    return rows


def uri(folder, name):
    data = (folder / "NFS2SE" / (name + ".png")).read_bytes()
    return "data:image/png;base64," + base64.b64encode(data).decode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test", type=Path)
    parser.add_argument("--ref", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--track", choices=["proving", "outback"], default="proving")
    parser.add_argument("--fog", type=Path, help="second CIF run of the same packets")
    parser.add_argument("--software", type=Path, help="independent software control")
    parser.add_argument("--live", type=Path, help="independent live CIF control")
    args = parser.parse_args()
    scores = json.loads((args.test / "comparison.json").read_text())
    rows = []
    outback = args.track == "outback"
    sources = {"ref": args.ref, "cif": args.test}
    if args.fog:
        sources["fog"] = args.fog
    for name, (title, caption) in (OUTBACK if outback else SCENES).items():
        pkt = Path("NFS2SE") / (name + ".PKT")
        if (args.test / pkt).read_bytes() != (args.ref / pkt).read_bytes():
            raise ValueError(f"unmatched frame {name}")
        row = dict(name=title, caption=caption, ref=uri(args.ref, name), key=name,
                   cif=uri(args.test, name), score=scores[name],
                   details=details(name, outback, sources))
        if args.fog:
            if (args.fog / pkt).read_bytes() != (args.ref / pkt).read_bytes():
                raise ValueError(f"unmatched fog frame {name}")
            row.update(fog=uri(args.fog, name),
                       other=json.loads((args.fog / "comparison.json").read_text())[name])
        rows.append(row)
    page = Path(__file__).with_name("gallery.html").read_text(encoding="utf8")
    if outback:
        page = page.replace("Proving Grounds", "Outback")
    if args.software or args.live:
        if not (args.software and args.live):
            parser.error("--software and --live must be provided together")
        for folder, game in [(args.live,"NFS2SEA.EXE"), (args.software,"NFS2SEN.EXE")]:
            log = (folder / "NFS2SE" / "CIFRUN.TXT").read_text()
            if game not in log or "Exit 0" not in log:
                raise ValueError(f"incomplete game run in {folder}")
        control = {
            "software": uri(args.software, "ACTIVE" if outback else "PLAY"),
            "live": uri(args.live, "PLAY"),
            "softCaption": ("Software at 89 on the bridge, with the blue sky and railings."
                            if outback else "Software at 154, beside the ship and a yellow rival."),
            "liveCaption": ("Retail Glide game on CIF at 116, under the arches with the darker sky."
                            if outback else "Glide game on CIF at 156. The test panel reads the loaded ATI driver and live counters.")
        }
        page = page.replace("/*CONTROL*/null",json.dumps(control))
    args.out.write_text(page.replace("/*DATA*/[]", json.dumps(rows)), encoding="utf8")


if __name__ == "__main__":
    main()

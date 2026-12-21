"""Decode NFS2TR01 traces on the host. The manifest order defines the record IDs."""
from collections import Counter
import argparse
import json
from pathlib import Path
import struct
import sys

names = [s[1:].split("@")[0] for s in
         (Path(__file__).resolve().parents[1] / "exports.txt").read_text().splitlines()]
record = struct.Struct("<26I")


def decode(path):
    frame = 0
    with Path(path).open("rb") as f:
        if f.read(8) != b"NFS2TR01":
            raise ValueError("Unrecognized trace header")
        while data := f.read(record.size):
            if len(data) != record.size:
                raise ValueError(f"Truncated record at byte {f.tell()-len(data)}")
            tick, thread, idx, count, argc, phase, *payload = record.unpack(data)
            if phase == 3:
                print("Warning: capture stopped at the trace size limit", file=sys.stderr)
                return
            if phase == 2:
                missing = names[idx] if idx < len(names) else "GLDREAL.DLL"
                raise ValueError(f"Cannot load {missing}, Win32 error {payload[0]}")
            if phase > 1 or idx >= len(names) or argc > 8 or not count:
                raise ValueError(f"Invalid record ending at byte {f.tell()}")
            name = names[idx]
            row = dict(frame=frame, tick=tick, thread=thread, name=name, count=count)
            sample = struct.pack("<12I", *payload[8:])
            if phase:
                if name == "grGlideGetVersion":
                    row["version"] = sample.split(b"\0")[0].decode("ascii", "replace")
                else:
                    row["result"] = payload[0]
                if name == "grLfbLock" and payload[0]:
                    row["lfb"] = payload[8:13]
                if name == "grSstQueryHardware" and payload[0]:
                    row["board_words"] = payload[8:]
            else:
                row["args"] = payload[:argc]
                if name.startswith("grDraw"):
                    row["vertex"] = [v if abs(v) < float("inf") else None
                                     for v in struct.unpack("<12f", sample)]
                if name in ("grTexDownloadMipMap", "grTexSource"):
                    row["texture"] = dict(zip(("smallLOD","largeLOD","aspect","format","data"),
                                               payload[8:13]))
                if name == "grFogTable":
                    row["fog_prefix"] = sample.hex()
                if name == "grBufferSwap":
                    frame += 1
            yield row


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("trace")
    p.add_argument("--jsonl", action="store_true")
    args = p.parse_args()
    totals = Counter()
    threads = set()
    for row in decode(args.trace):
        if args.jsonl:
            print(json.dumps(row))
        if "args" in row:
            totals[row["name"]] += row["count"]
            threads.add(row["thread"])
    if not args.jsonl:
        print(f"{sum(totals.values())} calls, {totals['grBufferSwap']} swaps, "
              f"{len(threads)} threads, {len(totals)} distinct functions")
        for name, count in sorted(totals.items()):
            print(f"{name:30} {count:10}")

"""Check conversion of an opaque white map without retail assets."""
from pathlib import Path
import struct
import subprocess
import tempfile

exe = Path("build/NFS2VQ.exe").resolve()
subprocess.run([exe, "--help"], check=True)
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    qfs = root / "sample.qfs"
    header = struct.pack("<4sII4s4sI", b"SHPI", 8232, 1, b"GIMX", b"0000", 24)
    payload = header + struct.pack("<B3xHH8x", 120, 64, 64) + b"\xff\xff"*4096
    stream = bytearray(b"\x10\xfb" + len(payload).to_bytes(3, "big"))
    for i in range(0, len(payload), 112):
        chunk = payload[i:i+112]
        stream.append(223 + len(chunk)//4)
        stream.extend(chunk)
    qfs.write_bytes(stream + b"\xfc")
    dest = root / "NFS2.VQP"
    subprocess.run([exe, qfs, qfs], cwd=root, check=True)
    data = dest.read_bytes()
    assert len(data) == 3116
    assert struct.unpack_from("<8s4I", data) == (b"NFS2VQ01", 1, 3445804485, 1487602949, 3092)
    assert data[24:28] == b"1tqv" and data[44:52] == b"\xff"*8
    tracks = root / "GAMEDATA/TRACKS/SE"
    tracks.mkdir(parents=True)
    (tracks / "TR000.QFS").write_bytes(qfs.read_bytes())
    subprocess.run([exe, root], cwd=root, check=True)
    assert dest.read_bytes() == data
    pc = tracks.parent / "PC"
    pc.mkdir()
    (pc / "TR000.QFS").write_bytes(b"software")
    (root / "TREX.QFS").write_bytes(b"car")
    tracks.rename(root / "Alternative layout")
    (root / "Alternative layout/TR000.QFS").rename(root / "Alternative layout/tr020m.qfs")
    dest.unlink()
    auto = subprocess.run([exe], cwd=root, capture_output=True, check=True, timeout=10)
    assert b"tr020m.qfs" in auto.stdout and b"Checking CD" not in auto.stdout
    assert dest.read_bytes() == data
    for source, hint in [(pc, b"Special Edition"), (root / "disc.iso", b"Mount or extract")]:
        result = subprocess.run([exe, source], cwd=root, capture_output=True)
        assert result.returncode == 1 and hint in result.stderr and dest.read_bytes() == data
    backup = root / "NFS2.BAK"
    assert not backup.exists()
    backup.write_bytes(b"keep")
    assert subprocess.run([exe, root], cwd=root, capture_output=True).returncode == 1
    assert backup.read_bytes() == b"keep" and dest.read_bytes() == data
    assert not list(root.glob("*.tmp"))
    for bad in [stream[:7], stream[:-10], bytes.fromhex("10fb00000c0403fc")]:
        qfs.write_bytes(bad)
        assert subprocess.run([exe, qfs], cwd=root, capture_output=True).returncode == 1
        assert dest.read_bytes() == data and not list(root.glob("*.tmp"))
print("PASS: automatic search, alternate layouts, CD layout, duplicate maps, pack encoding and invalid archive recovery")

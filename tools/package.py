"""Package the native DLL, settings, instructions and optional Windows converter."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import argparse
import hashlib
import re
import struct
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("binary", type=Path, nargs="?", default=Path("build/native/GLIDE2X.DLL"))
parser.add_argument("--with-converter", action="store_true")
args = parser.parse_args()
binary = args.binary
data = binary.read_bytes()
if len(data) < 64 or data[:2] != b"MZ":
    sys.exit("expected a Windows DLL")
pe, = struct.unpack_from("<I", data, 0x3c)
if (data[pe:pe+6] != b"PE\x00\x00\x4c\x01"
        or pe + 24 + 70 > len(data)
        or not (struct.unpack_from("<H", data, pe+22)[0] & 0x2000)  # IMAGE_FILE_DLL
        or struct.unpack_from("<H", data, pe+24)[0] != 0x10b  # PE32
        or struct.unpack_from("<HH", data, pe+24+48) != (4, 0)
        or struct.unpack_from("<H", data, pe+24+68)[0] != 2):
    sys.exit("expected an x86 Windows GUI DLL for subsystem 4.0")
manifest = set(Path("exports.txt").read_bytes().splitlines())
dump = subprocess.check_output(["dumpbin", "/exports", str(binary)])
names = set(re.findall(rb"^[ \t]+\d+[ \t]+[0-9A-F]+[ \t]+[0-9A-F]{8}[ \t]+(\S+)", dump, re.M))
if names != manifest or len(names) != 50:
    sys.exit("unexpected export table")
for symbol in [b"ATI3DCIF_Init", b"DirectDrawCreate", b"NFS2CIF.INI", b"GlideSkyFog"]:
    if symbol not in data:
        sys.exit("native code missing")
for forbidden in [b"GLDREAL.DLL", b"mockdrivers.dll", b"CIFLOG.TXT", b"GRID.RAW", b"NFS_CIF_STOP"]:
    if forbidden in data:
        sys.exit("unexpected test or proxy code")
files = {"GLIDE2X.DLL": data}
converter = Path("build/NFS2VQ.exe")
if args.with_converter:
    exe = converter.read_bytes()
    if len(exe) < 64 or exe[:2] != b"MZ" or b"NFS2VQ.exe" not in exe:
        sys.exit("expected the standalone NFS2VQ converter")
    pe, = struct.unpack_from("<I", exe, 0x3c)
    if (exe[pe:pe+6] != b"PE\x00\x00\x4c\x01"
            or pe + 24 + 70 > len(exe)
            or struct.unpack_from("<H", exe, pe+24)[0] != 0x10b
            or struct.unpack_from("<HH", exe, pe+24+48) != (4, 0)
            or struct.unpack_from("<H", exe, pe+24+68)[0] != 3):
        sys.exit("expected an x86 console converter for subsystem 4.0. Run vq.cmd.")
    files["NFS2VQ.exe"] = exe
for name in ["README.TXT","NFS2CIF.INI"]:
    text = Path("release",name).read_text(encoding="ascii").strip()
    files[name] = (text+"\n").replace("\n","\r\n").encode("ascii")
out = Path("build/release")
out.mkdir(parents=True,exist_ok=True)
zip_path = out/"Glide2-CIF-NFS2SE.zip"
with ZipFile(zip_path,"w",compression=ZIP_DEFLATED) as archive:
    for name,content in files.items():
        (out/name).write_bytes(content)
        archive.writestr(name,content)
with ZipFile(zip_path) as archive:
    if set(archive.namelist()) != set(files) or any(archive.read(n) != b for n,b in files.items()):
        sys.exit("archive mismatch")
sha = [hashlib.sha256(t.read_bytes()).hexdigest()+"  "+t.name for t in [out/"GLIDE2X.DLL",zip_path]]
(out/"SHA256SUMS.txt").write_text("\n".join(sha)+"\n",encoding="ascii")
print("PASS: x86 subsystem 4.0, 50 exports, native driver, clean archive")
print("\n".join(sha))

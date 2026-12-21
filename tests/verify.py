from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, "tools")
from report import decode, names


def exports(path):
    dump = subprocess.check_output(["dumpbin", "/exports", path])
    return set(re.findall(rb"^[ \t]+\d+[ \t]+[0-9A-F]+[ \t]+[0-9A-F]{8}[ \t]+(\S+)", dump, re.M))


proxy = Path("build/GLIDE2X.DLL")
manifest = set(Path("exports.txt").read_bytes().splitlines())
assert exports(proxy) == manifest and len(manifest) == 50
if len(sys.argv) > 1:
    cd = Path(sys.argv[1])
    game = (cd/"NFS2SEA.EXE").read_bytes()
    assert set(re.findall(rb"_g[ru]\w+@\d+", game)) == manifest
    for subdir in ("GLIDENR", "GLIDERSH"):
        assert manifest <= exports(cd/"SETUP"/subdir/"GLIDE2X.DLL")
    print("Matched retail executable and both CD export tables")

with tempfile.TemporaryDirectory(dir="build/test") as temp:
    folder = Path(temp).resolve()
    shutil.copy(proxy, folder)
    exe = shutil.copy("build/test/check.exe", folder)
    # Do not load any retail code. The first run deliberately lacks the mock.
    assert subprocess.run([exe], cwd=folder).returncode == 4
    try:
        list(decode(folder/"NFS000.TRC"))
    except ValueError as e:
        assert "GLDREAL.DLL" in str(e)
    else:
        raise AssertionError("Expected driver load error")
    shutil.copy("build/test/mock.dll", folder/"GLDREAL.DLL")
    subprocess.run([exe], cwd=folder, check=True)
    rows = list(decode(folder/"NFS001.TRC"))
    calls = [r for r in rows if "args" in r]
    assert [r["name"] for r in calls] == names
    assert sum(r["count"] for r in calls) == 59
    assert next(r for r in calls if r["name"] == "grDrawTriangle")["count"] == 10
    assert next(r["version"] for r in rows if "version" in r) == "2.4"
    assert next(r["lfb"] for r in rows if "lfb" in r)[0] == 123
    assert next(r["texture"] for r in rows if "texture" in r)["smallLOD"] == 123
    assert len([r for r in rows if "result" in r]) == 11
    assert calls[-1]["frame"] == 1
    shutil.copy("build/test/limited.dll", folder/"GLIDE2X.DLL")
    subprocess.run([exe], cwd=folder, check=True)
    limited = folder/"NFS002.TRC"
    assert limited.stat().st_size <= 2048
    report = subprocess.run([sys.executable, "-B", "tools/report.py", limited],
                            capture_output=True, text=True, check=True)
    assert "trace size limit" in report.stderr
    print("PASS: trace cap stops capture without stopping forwarding")
    print("PASS: 50 exports, 59 forwarded calls, outputs, draw grouping, missing driver, new trace")

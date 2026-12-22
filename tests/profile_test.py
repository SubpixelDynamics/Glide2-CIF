"""Exercise the profile CLI with small synthetic captures."""
from pathlib import Path
import subprocess
import sys
import tempfile

HEADER = "# ATI3DCIF=test frames=2 capped=0\n"
COLUMNS = ("frame,phase,period_us,submit_us,visible,used,ci8,uploads,evictions,"
           "reduced,drops,errors,restores,other,ok\n")
ROWS = "1,2,0,0,0,0,0,0,0,0,0,0,0,0,1\n2,2,20000,3000,0,0,0,0,0,0,0,0,0,0,1\n"

with tempfile.TemporaryDirectory() as folder:
    path = Path(folder) / "NCF000.CSV"
    command = [sys.executable, "-B", "tools/profile_report.py", str(path)]
    for header, rows, valid in [
        (HEADER, ROWS, True),
        (HEADER.replace("capped=0", "capped=1"), ROWS, False),
        (HEADER.replace("frames=2", "frames=12"), ROWS, False),
        (HEADER, ROWS.replace("\n2,", "\n3,"), False),
        (HEADER, ROWS.replace(",2,", ",0,"), False),
    ]:
        path.write_text(header + COLUMNS + rows, encoding="ascii")
        result = subprocess.run(command + ["--check"], capture_output=True, text=True)
        if (result.returncode == 0) != valid or (valid and '"fps": 50.0' not in result.stdout):
            raise SystemExit(f"Unexpected profile result: {result}")
    path.write_text(HEADER + COLUMNS.rstrip() + ",draw_us,merged_batches\n" +
                    "".join(row + ",2050,31\n" for row in ROWS.splitlines()), encoding="ascii")
    result = subprocess.run(command + ["--check"], capture_output=True, text=True, check=True)
    assert '"mean_draw_us": 2050' in result.stdout and '"mean_merged_batches": 31' in result.stdout
print("PASS: profile timing, cap, row count, continuity and rear-view checks")

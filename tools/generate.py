"""Generate flat x86 stack-slot adapters from the retail lookup names."""
import re
from pathlib import Path

if not __debug__:
    raise SystemExit("Disable PYTHONOPTIMIZE to run manifest checks")

symbols = Path("exports.txt").read_text().splitlines()
assert len(set(symbols)) == len(symbols) == 50
returns = set("""grSstQueryHardware grSstWinOpen grSstIsBusy grSstStatus
grTexCalcMemRequired grTexMinAddress grTexMaxAddress grLfbLock grLfbUnlock
grLfbReadRegion grLfbWriteRegion""".split())
ids, native = [], []
for symbol in symbols:
    name, size = re.fullmatch(r"_(g[ru]\w+)@(\d+)", symbol).groups()
    n, rem = divmod(int(size), 4)
    assert not rem and n <= 8
    ids.append(f"ID_{name}")
    ret = "DWORD" if name in returns else "void"
    params = ", ".join(f"DWORD a{j}" for j in range(n)) or "void"
    sig = f"__declspec(dllexport) {ret} WINAPI {name}({params})"
    if name == "grDrawTriangle":
        native += [sig+" {", "triangle((const float*)a0,(const float*)a1,(const float*)a2);", "}"]
    elif name == "grTexSource":
        native += [sig+" {", "source(a0,a1,a2,(const Info*)a3);", "}"]
    elif name == "grAlphaBlendFunction":
        native += [sig+" { g.blend=a1==4?CIF_ALPHA_ADD:CIF_ALPHA; }"]
    elif name == "grTexClampMode":
        native += [sig+" {", "DWORD next=(a1?CIF_CLAMP_S:0)|(a2?CIF_CLAMP_T:0);",
                   "if(g.clamp!=next){g.clamp=next;g.selected=NULL;}","}"]
    else:
        native += [sig+" {", "DWORD a[8];"]
        native += [f"a[{j}] = a{j};" for j in range(n)]
        native += [("return " if name in returns else "") + f"dispatch(ID_{name}, a);", "}"]

build = Path("build")
(build/"native.inc").write_text("\n".join(native)+"\n")
(build/"ids.h").write_text("enum {" + ",\n".join(ids) + ", ID_COUNT};\n"
    + "static const char *names[] = {\n" + ",\n".join(f'"{s}"' for s in symbols) + "};\n")

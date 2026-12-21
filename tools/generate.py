"""Generate flat x86 stack-slot adapters from the retail lookup names."""
import re
from pathlib import Path

if not __debug__:
    raise SystemExit("Disable PYTHONOPTIMIZE to run manifest and fixture checks")

symbols = Path("exports.txt").read_text().splitlines()
assert len(set(symbols)) == len(symbols) == 50
returns = set("""grSstQueryHardware grSstWinOpen grSstIsBusy grSstStatus
grTexCalcMemRequired grTexMinAddress grTexMaxAddress grLfbLock grLfbUnlock
grLfbReadRegion grLfbWriteRegion""".split())
output = returns | {"grGlideGetVersion"}
ids, wrappers, mocks, checks, native, invoke = [], [], [], [], [], []
for i, symbol in enumerate(symbols):
    name, size = re.fullmatch(r"_(g[ru]\w+)@(\d+)", symbol).groups()
    n, rem = divmod(int(size), 4)
    assert not rem and n <= 8
    ids.append(f"ID_{name}")
    ret = "DWORD" if name in returns else "void"
    params = ", ".join(f"DWORD a{j}" for j in range(n)) or "void"
    args = ", ".join(f"a{j}" for j in range(n))
    sig = f"__declspec(dllexport) {ret} WINAPI {name}({params})"
    td = f"typedef {ret} (WINAPI *Target)({params});"
    call = "fn(" + ", ".join(f"a[{j}]" for j in range(n)) + ")"
    invoke += [f"case ID_{name}: {{", td, "Target fn=(Target)targets[id];",
               ("return " + call + ";") if name in returns else (call + ";return 0;"), "}"]
    code = [sig+" {", td, "DWORD a[8];", "DWORD err = GetLastError();",
            "Target fn;"]
    if name in returns:
        code.append("DWORD result;")
    code += [f"a[{j}] = a{j};" for j in range(n)]
    code += [f"fn = (Target)before({i}, a, {n});",
             "if (!fn) return" + (" 0;" if name in returns else ";"),
             "SetLastError(err);",
             ("result = " if name in returns else "") + f"fn({args});"]
    if name in output:
        value = "result" if name in returns else "0"
        code += ["err = GetLastError();", f"after({i}, a, {value});", "SetLastError(err);"]
    if name in returns:
        code.append("return result;")
    wrappers.extend(code + ["}"])
    if name == "grDrawTriangle":
        native += [sig+" {", "triangle((const float*)a0,(const float*)a1,(const float*)a2);", "}"]
    elif name == "grTexSource":
        native += [sig+" {", "source(a0,a1,a2,(const Info*)a3);", "}"]
    else:
        native += [sig+" {", "DWORD a[8];"]
        native += [f"a[{j}] = a{j};" for j in range(n)]
        native += [("return " if name in returns else "") + f"dispatch(ID_{name}, a);", "}"]

    # Separate test DLL and executable exercise the actual Windows loader.
    values = [f"0x{0x41000000 + 16*i+j:x}UL" for j in range(n)]
    pointers = {"grDrawTriangle": [0,1,2], "grDrawPoint": [0], "grDrawLine": [0,1],
                "grTexSource": [3], "grTexDownloadMipMap": [3], "grLfbLock": [5],
                "grSstQueryHardware": [0], "grGlideGetVersion": [0]}.get(name, [])
    for j in pointers:
        values[j] = "(DWORD)data"
    mocks.append(sig+" {")
    for j, val in enumerate(values):
        test = f"*(DWORD*)a{j} != 123" if j in pointers else f"a{j} != {val}"
        mocks.append(f"if ({test}) ExitProcess({i+10});")
    if name == "grGlideGetVersion":
        mocks.append('lstrcpyA((char*)a0, "2.4");')
    mocks += [f"SetLastError({100+i});"]
    if name in returns:
        mocks.append(f"return {200+i};")
    mocks.append("}")
    call = "fn(" + ", ".join(values) + ")"
    checks += ["{", td, f'Target fn = (Target)GetProcAddress(lib, "{symbol}");',
               "if (!fn) return 2;", "data[0] = 123;",
               f"if ({call} != {200+i}) return 3;" if name in returns else call+";",
               f"if (GetLastError() != {100+i}) return 4;"]
    if name == "grGlideGetVersion":
        checks.append('if (lstrcmpA((char*)data,"2.4")) return 5;')
    if name == "grDrawTriangle":
        checks += [call+";" for _ in range(9)]
    checks.append("}")
build = Path("build")
(build/"native.inc").write_text("\n".join(native)+"\n")
(build/"invoke.inc").write_text("\n".join(invoke)+"\n")
(build/"ids.h").write_text("enum {" + ",\n".join(ids) + ", ID_COUNT};\n"
    + "static const char *names[] = {\n" + ",\n".join(f'"{s}"' for s in symbols) + "};\n")
for file, lines in (("adapters.inc", wrappers), ("mock.inc", mocks), ("checks.inc", checks)):
    (build/file).write_text("\n".join(lines)+"\n")

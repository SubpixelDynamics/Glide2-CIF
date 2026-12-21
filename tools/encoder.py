"""Select UVQConv's encoder without its platform-specific application code."""
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding="utf-8")
start = source.index("struct FBlock\n{")
end = source.index("struct FLevel\n{", start)
# End at a complete declaration, before the next section's comments.
blocks = source[start:source.rindex("\n}", start, end)+2]


def function(signature):
    pos = source.index(signature)
    return source[pos:source.index("\n}", pos)+2]


parts = [function("static inline u16 UVQ_Pack565("), blocks,
         function("static u32 UVQ_NearestCode(")]
Path("build/uvqencoder.inc").write_text("\n\n".join(parts)+"\n", encoding="utf-8")

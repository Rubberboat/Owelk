#!/usr/bin/env python3
"""A stand-in for LibreOffice's `soffice --headless --convert-to pdf --outdir DIR FILE`."""
import os
import sys

args = sys.argv[1:]
out = args[args.index("--outdir") + 1]
source = args[-1]
if os.path.basename(source).startswith("broken"):
    sys.exit(3)
stem = os.path.splitext(os.path.basename(source))[0]
with open(os.path.join(out, stem + ".pdf"), "wb") as f:
    f.write(b"%PDF-1.4\n% converted from " + os.path.basename(source).encode() + b"\n%%EOF\n")

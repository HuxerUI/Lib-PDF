"""Check both the linker's view and the dynamic loader's lookup of the staged SDK."""

import ctypes
import subprocess
import sys

nm, original, runtime = sys.argv[1:]


def exports(path):
    listing = subprocess.check_output([nm, "-D", "-g", "--defined-only", "-P", path])
    return {line.split()[0].decode() for line in listing.splitlines() if line.strip()}


expected = {name for name in exports(original) if name.startswith(("FPDF", "FORM_", "FSDK_"))}
actual = exports(runtime)
if not expected or actual != expected:
    sys.exit(f"Missing PDFium API: {expected - actual}, unexpected exports: {actual - expected}")

# nm reads .dynsym directly. Resolve every function too, to catch broken hash chains.
library = ctypes.CDLL(runtime)
for name in expected:
    getattr(library, name.split("@")[0])
print(f"Verified {len(expected)} PDFium exports")

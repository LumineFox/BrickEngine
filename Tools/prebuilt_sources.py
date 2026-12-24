# Lists a template's C++ sources for build/linux/Prebuilt/<Template>/Plugins.sources:
#   "<fnv-1a 64 hex> <size> <path>" per file - everything under Plugins/, and the C++ files under Assets/.
# The Build window on Windows compares a project's files with this list to know whether the ready-made
# Linux plugins fit it. Used by Tools/package_windows.sh.
import os, sys

root = sys.argv[1]

def fnv(data):
    h = 1469598103934665603
    for b in data:
        h ^= b
        h = (h * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h

def listed(rel):     # what the editor compiles: everything under Plugins/, C++ files under Assets/
    return rel.startswith("Plugins/") or rel.endswith((".cpp", ".h", ".hpp"))

for top in ("Plugins", "Assets"):
    for dirpath, dirs, files in os.walk(os.path.join(root, top)):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(dirpath, f)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            if not listed(rel):
                continue
            data = open(p, "rb").read()
            print(fnv(data), len(data), rel)

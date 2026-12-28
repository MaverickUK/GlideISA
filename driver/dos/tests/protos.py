#!/usr/bin/env python3
"""Prints prototypes for every exported call, taken from the driver's sources."""
import re, sys
print('#pragma once\n#include "glide2x.h"')
seen = set()
for f in sys.argv[1:]:
    for m in re.finditer(r'^((?:const )?\w+(?: ?\*)?) ?\*?\s*GAPI (\w+)\(([^)]*)\)\s*\{', open(f).read(), re.M):
        line = m.group(0).split('{')[0].replace('GAPI ', '').strip()
        if m.group(2) not in seen: seen.add(m.group(2)); print(line + ';')

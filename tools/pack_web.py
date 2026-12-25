#!/usr/bin/env python3
"""Gzip-compress web/index.html into include/web_index_gz.h (PROGMEM)."""
import gzip
from pathlib import Path

root = Path(__file__).resolve().parent.parent
src = (root / "web" / "index.html").read_bytes()
gz = gzip.compress(src, compresslevel=9)

out = root / "include" / "web_index_gz.h"
lines = [
    "#pragma once",
    "#include <pgmspace.h>",
    f"// Auto-generated gzipped web/index.html ({len(src)}B -> {len(gz)}B)",
    "const uint8_t WEB_INDEX_GZ[] PROGMEM = {",
]
for i in range(0, len(gz), 16):
    lines.append("  " + ", ".join(f"0x{b:02X}" for b in gz[i : i + 16]) + ",")
lines.append("};")
lines.append(f"const uint32_t WEB_INDEX_GZ_LEN = {len(gz)};")
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"Packed web/index.html: {len(src)} bytes -> {len(gz)} bytes ({out.name})")

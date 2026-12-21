"""PlatformIO pre-build step: web/index.html -> src/index_html.h (gzipped bytes).

Also runnable by hand: python3 tools/embed_html.py
"""
import gzip
import os

try:
    Import("env")  # noqa: F821  (PlatformIO/SCons)
    ROOT = env["PROJECT_DIR"]  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

src = os.path.join(ROOT, "web", "index.html")
dst = os.path.join(ROOT, "src", "index_html.h")

with open(src, "rb") as f:
    html = f.read()
gz = gzip.compress(html, compresslevel=9, mtime=0)

lines = [
    "// Generated from web/index.html by tools/embed_html.py. Do not edit.",
    "#pragma once",
    "#include <Arduino.h>",
    f"constexpr size_t INDEX_HTML_GZ_LEN = {len(gz)};  // {len(html)} bytes uncompressed",
    "const uint8_t INDEX_HTML_GZ[] PROGMEM = {",
]
for i in range(0, len(gz), 20):
    lines.append("  " + ",".join(str(b) for b in gz[i:i + 20]) + ",")
lines.append("};")
out = "\n".join(lines) + "\n"

old = open(dst).read() if os.path.exists(dst) else None
if old != out:
    with open(dst, "w") as f:
        f.write(out)
    print(f"embed_html: {len(html)} -> {len(gz)} bytes gz")

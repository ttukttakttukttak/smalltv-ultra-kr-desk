Import("env")
from pathlib import Path

tft_dir = Path(env["PROJECT_LIBDEPS_DIR"]) / env["PIOENV"] / "TFT_eSPI"
proc_h = tft_dir / "Processors" / "TFT_eSPI_ESP8266.h"
h_file = tft_dir / "Extensions" / "Smooth_font.h"
cpp_file = tft_dir / "Extensions" / "Smooth_font.cpp"

# Include LittleFS.h at top-level in TFT_eSPI_ESP8266.h (not inside class body)
if proc_h.exists():
    txt = proc_h.read_text(encoding="utf-8")
    if "#include <LittleFS.h>" not in txt and "#include <FS.h>" in txt:
        txt = txt.replace("#include <FS.h>", "#include <FS.h>\n  #include <LittleFS.h>", 1)
        proc_h.write_text(txt, encoding="utf-8")
        print("[patch_tft_littlefs] Added #include <LittleFS.h> to TFT_eSPI_ESP8266.h")

if h_file.exists():
    txt = h_file.read_text(encoding="utf-8")
    changed = False
    if txt.startswith("#include <LittleFS.h>\n"):
        txt = txt[len("#include <LittleFS.h>\n"):]
        changed = True
    if "fontFS  = SPIFFS;" in txt:
        txt = txt.replace("fs::FS   &fontFS  = SPIFFS;", "fs::FS   &fontFS  = LittleFS;")
        changed = True
    if changed:
        h_file.write_text(txt, encoding="utf-8")
        print("[patch_tft_littlefs] Updated Smooth_font.h to use LittleFS")

if cpp_file.exists():
    txt = cpp_file.read_text(encoding="utf-8")
    if "if(spiffs) fontFS = SPIFFS;" in txt:
        txt = txt.replace("if(spiffs) fontFS = SPIFFS;", "if(spiffs) fontFS = LittleFS;")
        cpp_file.write_text(txt, encoding="utf-8")
        print("[patch_tft_littlefs] Updated Smooth_font.cpp to use LittleFS")

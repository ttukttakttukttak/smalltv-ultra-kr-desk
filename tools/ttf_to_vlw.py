#!/usr/bin/env python3
"""
TTF/OTF/TTC -> TFT_eSPI SmoothFont (.vlw) & C PROGMEM header (.h) generator.
Generates anti-aliased Korean + ASCII + digit .vlw fonts for SmallTV-Ultra (ESP8266).
"""
import argparse
import struct
from pathlib import Path
from PIL import ImageFont

CLOCK_CHARS = "0123456789:.-°"
SEC_CHARS = "0123456789:"
TEMP_CHARS = "0123456789:.-+°%C/"
UI_ASCII = "".join(chr(c) for c in range(0x20, 0x7F)) + "°·"
# Unicode-sorted Korean UI/weather/date/admin syllable set (compact PROGMEM footprint)
UI_KOREAN = (
    "가강개거건결경계고공관광구군금기김길꺼끊나남날내너년노논눈는능"
    "다달당대덕도동됨들등라람래러력령로록률리림마만많맑망매먼면명모목무문물미밀"
    "바박밤방배버별병보복봉부북분불비빈사산상새서석선설성세소속송수순습시신실심"
    "아안암양어업여연영예오옥온완용우운울원월위유율읍응의이인일임"
    "자작잔장재저적전점정제조종좌주준중증지진질집차창천철청체초추충취치칠"
    "탄태택터통특파판평포표풍하학한함합해현호화확환황효후흐흥"
)


def scan_source_hangul(project_root: Path) -> str:
    """Auto-collect every Hangul syllable present in src/*.cpp and include/*.h so UI text never shows □."""
    chars = set()
    for folder in ("src", "include"):
        d = project_root / folder
        if not d.exists():
            continue
        for p in d.glob("*"):
            if p.suffix in (".cpp", ".h"):
                for ch in p.read_text(encoding="utf-8", errors="ignore"):
                    if "\uAC00" <= ch <= "\uD7A3":
                        chars.add(ch)
    return "".join(sorted(chars))


def unique_chars(text: str) -> list[int]:
    seen = set()
    out = []
    for ch in text:
        cp = ord(ch)
        if cp not in seen:
            seen.add(cp)
            out.append(cp)
    out.sort()
    return out


def build_vlw_bytes(font_path: str, size: int, charset: str, index: int = 0, tabular_digits: bool = False) -> bytes:
    font = ImageFont.truetype(font_path, size=size, index=index)
    ascent, descent = font.getmetrics()
    codepoints = unique_chars(charset)

    max_digit_adv = 0
    if tabular_digits:
        max_digit_adv = max(int(round(font.getlength(d))) for d in "0123456789")

    metrics = []
    bitmaps = []

    for cp in codepoints:
        ch = chr(cp)
        raw_adv = int(round(font.getlength(ch)))
        if ch == " ":
            metrics.append((cp, 0, 0, max(raw_adv, size // 3), 0, 0, 0))
            bitmaps.append(b"")
            continue

        mask, (off_x, off_y) = font.getmask2(ch, mode="L", anchor="ls")
        w, h = mask.size
        if w == 0 or h == 0:
            metrics.append((cp, 0, 0, max(raw_adv, 1), 0, 0, 0))
            bitmaps.append(b"")
            continue

        gdY = -off_y
        gdX = off_x
        adv = max(raw_adv, w)
        if tabular_digits and "0" <= ch <= "9" and max_digit_adv >= adv:
            gdX += (max_digit_adv - raw_adv) // 2
            adv = max_digit_adv
        raw = bytes(mask)
        assert len(raw) == w * h
        metrics.append((cp, h, w, adv, gdY, gdX, 0))
        bitmaps.append(raw)

    buf = bytearray()
    buf += struct.pack(">6I", len(metrics), 11, size, 0, ascent, descent)
    for (cp, h, w, adv, gdY, gdX, pad) in metrics:
        buf += struct.pack(">4I2iI", cp, h, w, adv, gdY, gdX, pad)
    for bm in bitmaps:
        buf += bm
    return bytes(buf)


def write_c_header(data: bytes, var_name: str, out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "#pragma once",
        "#include <pgmspace.h>",
        f"// Auto-generated TFT_eSPI SmoothFont (.vlw) — {len(data)} bytes",
        f"const uint8_t {var_name}[] PROGMEM = {{",
    ]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + 16])
        lines.append(f"  {chunk},")
    lines.append("};")
    lines.append(f"const uint32_t {var_name}_len = {len(data)};")
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def generate_defaults(project_root: Path) -> None:
    win_fonts = Path(r"C:\Windows\Fonts")

    def pick(*names: str) -> str:
        for n in names:
            p = win_fonts / n
            if p.exists():
                return str(p)
        raise FileNotFoundError(f"None of {names} found in {win_fonts}")

    pretendard_b = pick("Pretendard-Bold.ttf", "malgunbd.ttf")
    pretendard_sb = pick("Pretendard-SemiBold.ttf", "malgunbd.ttf")
    pretendard_m = pick("Pretendard-Medium.ttf", "malgun.ttf")

    ds_dir = project_root / "assets" / "fonts"
    if not (ds_dir / "DS-DIGIB.TTF").exists():
        ds_dir = Path.home() / "Downloads" / "ds_digital"
    ds_digib = ds_dir / "DS-DIGIB.TTF"
    ds_digii = ds_dir / "DS-DIGII.TTF"
    default_clock_ttf = str(ds_digib) if ds_digib.exists() else pretendard_b
    default_clock_sz = 62 if ds_digib.exists() else 48

    # 1. Built-in PROGMEM fonts:
    #    - clock: DS-DIGIB 62px tabular (or Pretendard 48px fallback)
    #    - temp:  24px SemiBold (weather temperature / OTA %)
    #    - ui:    18px Medium (ASCII + expanded nationwide Korean + all src/include Hangul)
    full_ui_charset = UI_ASCII + UI_KOREAN + scan_source_hangul(project_root)
    clock_vlw = build_vlw_bytes(default_clock_ttf, default_clock_sz, CLOCK_CHARS, tabular_digits=True)
    temp_vlw = build_vlw_bytes(pretendard_sb, 24, TEMP_CHARS)
    ui_vlw = build_vlw_bytes(pretendard_m, 18, full_ui_charset)

    inc_fonts = project_root / "include" / "fonts"
    write_c_header(clock_vlw, "FONT_CLOCK_DEFAULT", inc_fonts / "font_clock_default.h")
    write_c_header(temp_vlw, "FONT_TEMP_DEFAULT", inc_fonts / "font_temp_default.h")
    write_c_header(ui_vlw, "FONT_UI_DEFAULT", inc_fonts / "font_ui_default.h")
    u_cnt = len(unique_chars(full_ui_charset))
    tot_kb = (len(clock_vlw) + len(temp_vlw) + len(ui_vlw)) / 1024
    print(
        f"Built-in PROGMEM fonts generated: clock({Path(default_clock_ttf).name} {default_clock_sz}px)={len(clock_vlw)}B, "
        f"temp24={len(temp_vlw)}B, ui={len(ui_vlw)}B ({u_cnt} glyphs) | total={tot_kb:.1f} KB"
    )

    # 2. Extra uploadable preset .vlw files in fonts_presets/
    presets_dir = project_root / "fonts_presets"
    presets_dir.mkdir(parents=True, exist_ok=True)
    clock_presets = [
        ("clock_pretendard_bold.vlw", pick("Pretendard-Bold.ttf", "malgunbd.ttf"), 48),
        ("clock_consolas_digital.vlw", pick("consolab.ttf", "arialbd.ttf"), 46),
        ("clock_bahnschrift.vlw", pick("bahnschrift.ttf", "segoeuib.ttf"), 48),
        ("clock_kopub_batang.vlw", pick("KOPUBWORLD BATANG BOLD.ttf", "KOPUB BATANG BOLD.ttf", "malgunbd.ttf"), 46),
        ("clock_malgun_bold.vlw", pick("malgunbd.ttf"), 48),
    ]
    if ds_digib.exists():
        clock_presets.insert(0, ("clock_ds_digital_bold.vlw", str(ds_digib), 62))
    if ds_digii.exists():
        clock_presets.insert(1, ("clock_ds_digital_italic.vlw", str(ds_digii), 62))
    ui_presets = [
        ("ui_pretendard.vlw", pick("Pretendard-Medium.ttf", "malgun.ttf"), 18),
        ("ui_malgun_bold.vlw", pick("malgunbd.ttf"), 18),
        ("ui_kopub_dotum.vlw", pick("KOPUBWORLD DOTUM MEDIUM.ttf", "KOPUB DOTUM MEDIUM.ttf", "malgun.ttf"), 18),
        ("ui_kopub_batang.vlw", pick("KOPUBWORLD BATANG BOLD.ttf", "KOPUB BATANG BOLD.ttf", "malgun.ttf"), 18),
        ("ui_hansantteut.vlw", pick("HanSantteutDotum-Bold.ttf", "malgunbd.ttf"), 18),
    ]
    for name, fpath, sz in clock_presets:
        data = build_vlw_bytes(fpath, sz, CLOCK_CHARS, tabular_digits=True)
        (presets_dir / name).write_bytes(data)
    for name, fpath, sz in ui_presets:
        data = build_vlw_bytes(fpath, sz, full_ui_charset)
        (presets_dir / name).write_bytes(data)
    print(f"Updated {len(clock_presets)+len(ui_presets)} preset .vlw files in {presets_dir}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Convert TTF/OTF to TFT_eSPI .vlw font")
    ap.add_argument("--defaults", action="store_true", help="Generate default PROGMEM headers and preset .vlw files")
    ap.add_argument("--ttf", help="Input TTF/OTF/TTC font file")
    ap.add_argument("--size", type=int, default=18, help="Font pixel size")
    ap.add_argument("--mode", choices=["clock", "sec", "temp", "ui"], default="ui", help="Charset preset")
    ap.add_argument("--extra", default="", help="Extra characters to include (e.g. custom city name)")
    ap.add_argument("--out", help="Output .vlw file path")
    args = ap.parse_args()

    if args.defaults:
        generate_defaults(Path(__file__).resolve().parent.parent)
        return

    if not args.ttf or not args.out:
        ap.error("--ttf and --out are required unless --defaults is specified")

    charset_map = {
        "clock": CLOCK_CHARS,
        "sec": SEC_CHARS,
        "temp": TEMP_CHARS,
        "ui": UI_ASCII + UI_KOREAN,
    }
    charset = charset_map[args.mode] + args.extra
    data = build_vlw_bytes(args.ttf, args.size, charset)
    out_p = Path(args.out)
    out_p.parent.mkdir(parents=True, exist_ok=True)
    out_p.write_bytes(data)
    print(f"Wrote {out_p} ({len(data)} bytes)")


if __name__ == "__main__":
    main()

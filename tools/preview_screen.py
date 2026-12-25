#!/usr/bin/env python3
"""Renders all 3 SmallTV-Ultra themes side-by-side using the actual generated .vlw binary files."""
import struct
import sys
from pathlib import Path
from PIL import Image, ImageDraw


class VlwFont:
    def __init__(self, data: bytes):
        self.gCount, version, self.fontSize, _, self.ascent, self.descent = struct.unpack_from(">6I", data, 0)
        assert version == 11
        self.glyphs = {}
        off = 24
        entries = []
        for _ in range(self.gCount):
            cp, h, w, adv, gdY, gdX, _ = struct.unpack_from(">4I2iI", data, off)
            off += 28
            entries.append((cp, h, w, adv, gdY, gdX))
        for cp, h, w, adv, gdY, gdX in entries:
            bm = data[off : off + w * h]
            off += w * h
            self.glyphs[cp] = (h, w, adv, gdY, gdX, bm)

    def text_width(self, text: str) -> int:
        return sum(self.glyphs[ord(c)][2] for c in text if ord(c) in self.glyphs)

    def draw(self, img: Image.Image, text: str, x: int, y: int, color: tuple[int, int, int], datum: str = "TL"):
        tw = self.text_width(text)
        th = self.ascent + self.descent
        if datum in ("MC", "TC", "BC"):
            x -= tw // 2
        elif datum in ("TR", "MR", "BR"):
            x -= tw
        if datum in ("MC", "ML", "MR"):
            y -= th // 2
        elif datum in ("BL", "BC", "BR"):
            y -= th
        px = img.load()
        cx = x
        for ch in text:
            cp = ord(ch)
            if cp not in self.glyphs:
                continue
            h, w, adv, gdY, gdX, bm = self.glyphs[cp]
            gx0, gy0 = cx + gdX, y + self.ascent - gdY
            for row in range(h):
                py = gy0 + row
                if 0 <= py < img.height:
                    for col in range(w):
                        px_x = gx0 + col
                        if 0 <= px_x < img.width:
                            a = bm[row * w + col]
                            if a:
                                bg = px[px_x, py]
                                px[px_x, py] = (
                                    (color[0] * a + bg[0] * (255 - a)) // 255,
                                    (color[1] * a + bg[1] * (255 - a)) // 255,
                                    (color[2] * a + bg[2] * (255 - a)) // 255,
                                )
            cx += adv


BG = (11, 14, 20)
CARD = (21, 27, 38)
BORDER = (36, 48, 68)
ACCENT = (56, 189, 248)
WHITE = (255, 255, 255)
DATE_C = (203, 213, 225)
TEMP_C = (250, 204, 21)
BLUE = (96, 165, 250)
ORANGE = (251, 146, 60)
LIGHT = (203, 213, 225)
MUTED = (132, 145, 165)
GREEN = (74, 222, 128)


def draw_icon_partly(d: ImageDraw.ImageDraw, x: int, y: int):
    d.ellipse((x + 29, y + 9, x + 47, y + 27), fill=TEMP_C)
    d.ellipse((x + 5, y + 29, x + 27, y + 51), fill=WHITE)
    d.ellipse((x + 18, y + 22, x + 44, y + 48), fill=WHITE)
    d.ellipse((x + 35, y + 32, x + 53, y + 50), fill=WHITE)
    d.rounded_rectangle((x + 5, y + 40, x + 53, y + 52), radius=6, fill=WHITE)


def draw_mini_cloud(d, cx, cy, col):
    d.ellipse((cx - 13, cy - 4, cx - 1, cy + 8), fill=col)
    d.ellipse((cx - 6, cy - 8, cx + 8, cy + 6), fill=col)
    d.ellipse((cx + 3, cy - 2, cx + 13, cy + 8), fill=col)
    d.rounded_rectangle((cx - 13, cy + 2, cx + 13, cy + 9), radius=3, fill=col)


def draw_mini_icon(d, cx, cy, kind):
    if kind == 0:  # moon
        d.ellipse((cx - 8, cy - 8, cx + 8, cy + 8), fill=TEMP_C)
        d.ellipse((cx - 3, cy - 10, cx + 11, cy + 4), fill=BG)
    elif kind == 2:  # cloudy
        draw_mini_cloud(d, cx + 2, cy - 3, MUTED)
        draw_mini_cloud(d, cx - 1, cy + 2, LIGHT)
    elif kind == 4:  # rain
        draw_mini_cloud(d, cx, cy - 4, LIGHT)
        for i in (-1, 0, 1):
            rx = cx + i * 7
            d.line((rx, cy + 7, rx - 2, cy + 12), fill=BLUE, width=2)


def draw_date(img, f_ui, y):
    f_ui.draw(img, "2026년 12월 18일 금", 120, y, DATE_C, "TC")


def draw_uniform_clock(img, f_clock, y):
    hm, sec = "19:30", ":07"
    hw, sw = f_clock.text_width(hm), f_clock.text_width(sec)
    sx = (240 - hw - sw) // 2
    f_clock.draw(img, hm, sx, y, WHITE, "TL")
    f_clock.draw(img, sec, sx + hw, y, ACCENT, "TL")


def main():
    root = Path(__file__).resolve().parent.parent
    sys.path.insert(0, str(root / "tools"))
    from ttf_to_vlw import build_vlw_bytes, TEMP_CHARS

    f_clock = VlwFont((root / "fonts_presets" / "clock_ds_digital_bold.vlw").read_bytes())
    f_temp = VlwFont(build_vlw_bytes(r"C:\Windows\Fonts\Pretendard-SemiBold.ttf", 24, TEMP_CHARS))
    f_ui = VlwFont((root / "fonts_presets" / "ui_pretendard.vlw").read_bytes())

    panels = []

    # 1. Dashboard (Theme 0)
    im = Image.new("RGB", (240, 240), BG)
    d = ImageDraw.Draw(im)
    f_ui.draw(im, "서울특별시", 12, 8, ACCENT, "TL")
    d.ellipse((222, 12, 230, 20), fill=GREEN)
    draw_date(im, f_ui, 36)
    draw_uniform_clock(im, f_clock, 60)
    d.line((12, 125, 228, 125), fill=BORDER)
    draw_icon_partly(d, 14, 140)
    f_temp.draw(im, "6.0°", 82, 144, TEMP_C, "TL")
    f_ui.draw(im, "흐림", 82 + f_temp.text_width("6.0°") + 8, 148, WHITE, "TL")
    f_ui.draw(im, "최저 -1°", 82, 176, BLUE, "TL")
    f_ui.draw(im, "최고 9°", 156, 176, ORANGE, "TL")
    d.line((16, 204, 224, 204), fill=BORDER)
    f_ui.draw(im, "체감6° · 습도70% · 강수30%", 120, 221, LIGHT, "MC")
    panels.append(im)

    # 2. Hourly 4-Hour Forecast (Theme 1)
    im = Image.new("RGB", (240, 240), BG)
    d = ImageDraw.Draw(im)
    f_ui.draw(im, "서울특별시", 8, 6, ACCENT, "TL")
    rx = 234
    f_ui.draw(im, "9°", rx, 6, ORANGE, "TR")
    rx -= f_ui.text_width("9°") + 2
    d.polygon([(rx - 3, 10), (rx - 6, 16), (rx, 16)], fill=ORANGE)
    rx -= 9
    f_ui.draw(im, "-1°", rx, 6, BLUE, "TR")
    rx -= f_ui.text_width("-1°") + 2
    d.polygon([(rx - 3, 17), (rx - 6, 11), (rx, 11)], fill=BLUE)
    rx -= 11
    f_ui.draw(im, "6.0°", rx, 6, TEMP_C, "TR")

    draw_date(im, f_ui, 30)
    draw_uniform_clock(im, f_clock, 52)

    d.line((10, 114, 230, 114), fill=BORDER)
    for col in (1, 2, 3):
        vx = col * 60
        d.line((vx, 124, vx, 228), fill=BORDER)
    slots = [("20시", 2, "6°", 30), ("21시", 2, "5°", 30), ("22시", 4, "5°", 40), ("23시", 0, "4°", 0)]
    for i, (h, k, tmp, pop) in enumerate(slots):
        mx = i * 60 + 30
        f_ui.draw(im, h, mx, 132, ACCENT, "MC")
        draw_mini_icon(d, mx, 166, k)
        f_ui.draw(im, tmp, mx, 199, WHITE, "MC")
        f_ui.draw(im, f"{pop}%", mx, 223, BLUE if pop >= 30 else MUTED, "MC")
    panels.append(im)

    # 3. Minimal (Theme 2)
    im = Image.new("RGB", (240, 240), BG)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((70, 30, 170, 33), radius=1, fill=ACCENT)
    draw_date(im, f_ui, 48)
    draw_uniform_clock(im, f_clock, 88)
    d.rounded_rectangle((70, 166, 170, 169), radius=1, fill=BORDER)
    f_ui.draw(im, "서울특별시 · 6.0° 흐림", 120, 194, LIGHT, "MC")
    panels.append(im)

    strip = Image.new("RGB", (240 * 3 + 16 * 2, 240), (30, 36, 48))
    for i, p in enumerate(panels):
        strip.paste(p, (i * 256, 0))
    out = root / "preview_themes.png"
    strip.save(out)
    print(f"Saved 3-theme preview to {out}")


if __name__ == "__main__":
    main()

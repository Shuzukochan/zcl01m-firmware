#!/usr/bin/env python3
"""Render Vietnamese OLED screens to a PNG for review on a PC.

Reads the 5x7 font straight from ui_outputs.c and mirrors the Vietnamese mark
placement in vi_draw_marks()/vi_adjust_top(). Usage:
    python oled_preview_vi.py out.png
"""
from __future__ import annotations

import re
import struct
import sys
import unicodedata
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUTPUTS = ROOT / "firmware" / "lab" / "ui-test" / "main" / "ui_outputs.c"
LANG_VI = ROOT / "firmware" / "production" / "main" / "lang_vi.c"
W, H = 64, 48


def c_table(source: str, name: str) -> list[list[int]]:
    body = re.search(rf"{name}\[[^\]]*\]\[5\] = \{{(.*?)\n\}};", source, re.S).group(1)
    return [[int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", row)]
            for row in re.findall(r"\{([^{}]*)\}", body)]


SRC = OUTPUTS.read_text(encoding="utf-8")
DIGITS = c_table(SRC, "s_font_digits")
UPPER = c_table(SRC, "s_font_upper")
PUNCT = {":": [0x00, 0x36, 0x36, 0x00, 0x00], "-": [0x08] * 5, ".": [0x00, 0x60, 0x60, 0x00, 0x00],
         "/": [0x20, 0x10, 0x08, 0x04, 0x02], "?": [0x02, 0x01, 0x51, 0x09, 0x06],
         "+": [0x08, 0x08, 0x3e, 0x08, 0x08], "°": [0x06, 0x09, 0x09, 0x06, 0x00],
         ">": [0x41, 0x22, 0x14, 0x08, 0x00], "!": [0x00, 0x00, 0x5f, 0x00, 0x00]}

TONES = {"̀": "grave", "́": "acute", "̉": "hook", "̃": "tilde", "̣": "dot"}
MARKS = {"̂": "circ", "̆": "breve", "̛": "horn"}


def decompose(ch: str) -> tuple[str, str | None, str | None] | None:
    if ch in "Đđ":
        return "D", "stroke", None
    nfd = unicodedata.normalize("NFD", ch.upper())
    if len(nfd) < 2 or not ("A" <= nfd[0] <= "Z"):
        return None
    mark = next((MARKS[c] for c in nfd[1:] if c in MARKS), None)
    tone = next((TONES[c] for c in nfd[1:] if c in TONES), None)
    return nfd[0], mark, tone


def glyph(ch: str) -> list[int]:
    d = decompose(ch)
    if d:
        ch = d[0]
    ch = ch.upper()
    if ch.isdigit():
        return DIGITS[int(ch)]
    if "A" <= ch <= "Z":
        return UPPER[ord(ch) - 65]
    return PUNCT.get(ch, [0] * 5)


def rows_above(ch: str) -> int:
    d = decompose(ch)
    if not d:
        return 0
    _, mark, tone = d
    tone_above = tone not in (None, "dot")
    hat = mark in ("circ", "breve")
    return 2 if (hat or tone_above or mark == "horn") else 0


def mark_pixels(ch: str) -> list[tuple[int, int]]:
    d = decompose(ch)
    if not d:
        return []
    _, mark, tone = d
    tone_above = tone not in (None, "dot")
    hat = mark in ("circ", "breve")
    px: list[tuple[int, int]] = []
    if mark == "circ":
        px += [(0, -1), (1, -2), (2, -1)] if tone_above else [(1, -1), (2, -2), (3, -1)]
    elif mark == "breve":
        px += [(0, -2), (1, -1), (2, -2)] if tone_above else [(1, -2), (2, -1), (3, -2)]
    elif mark == "horn":
        px += [(5, 0), (5, -1)]
    elif mark == "stroke":
        px += [(1, 3), (2, 3)]
    if hat and tone_above:
        px += {"acute": [(4, -2), (3, -1)], "grave": [(3, -2), (4, -1)],
               "hook": [(3, -2), (4, -2), (4, -1)], "tilde": [(3, -2), (4, -2)]}[tone]
    elif tone_above:
        px += {"acute": [(3, -2), (2, -1)], "grave": [(1, -2), (2, -1)],
               "hook": [(1, -2), (2, -2), (2, -1)],
               "tilde": [(0, -1), (1, -2), (2, -2), (3, -1), (4, -2)]}[tone]
    if tone == "dot":
        px.append((2, 7))
    return px


class Frame:
    def __init__(self) -> None:
        self.px = [[False] * W for _ in range(H)]

    def set(self, x: int, y: int) -> None:
        if 0 <= x < W and 0 <= y < H:
            self.px[y][x] = True

    def text(self, s: str, x: int, y: int, sx: int = 1, sy: int = 1, compact: bool = False) -> None:
        y = max(y, max((rows_above(c) for c in s), default=0) * sy)
        for ch in s:
            for dx, dy in mark_pixels(ch):
                for i in range(sx):
                    for j in range(sy):
                        self.set(x + dx * sx + i, y + dy * sy + j)
            for gx, col in enumerate(glyph(ch)):
                for gy in range(7):
                    if col >> gy & 1:
                        for i in range(sx):
                            for j in range(sy):
                                self.set(x + gx * sx + i, y + gy * sy + j)
            x += (5 if compact else 6) * sx

    def width(self, s: str, sx: int = 1, compact: bool = False) -> int:
        return len(s) * 5 * sx + (0 if compact else (len(s) - 1) * sx)

    def centered_fit(self, s: str, y: int, sx: int = 1, sy: int = 1) -> None:
        if self.width(s, sx) <= W:
            self.text(s, (W - self.width(s, sx)) // 2, y, sx, sy)
        else:
            self.text(s, (W - self.width(s, sx, True)) // 2, y, sx, sy, compact=True)

    def lines(self, rows: list[str]) -> "Frame":
        marks = any(decompose(c) for r in rows for c in r)
        for i, r in enumerate(rows):
            if r:
                y = (2, 12, 22, 32, 41)[i] if marks else i * 10
                self.text(r, 0, y, compact=self.width(r) > W)
        return self

    def menu(self, index: int, label: str, subtitle: str = "") -> "Frame":
        self.centered_fit(str(index), 2)
        if subtitle:
            self.centered_fit(subtitle, 14)
        sx = 2 if len(label) <= 5 and self.width(label, 2) <= W else 1
        self.text(label, (W - self.width(label, sx)) // 2, 21 + (20 - 14) // 2, sx, 2)
        return self


def write_png(path: Path, frames: list[tuple[str, Frame]], scale: int = 5, cols: int = 3) -> None:
    pad = 6
    rows = (len(frames) + cols - 1) // cols
    cw, ch = W * scale + pad, H * scale + pad
    img = [[(40, 40, 40)] * (cols * cw + pad) for _ in range(rows * ch + pad)]
    for n, (_, f) in enumerate(frames):
        ox, oy = pad + (n % cols) * cw, pad + (n // cols) * ch
        for y in range(H):
            for x in range(W):
                c = (120, 220, 255) if f.px[y][x] else (0, 0, 0)
                for i in range(scale):
                    for j in range(scale):
                        img[oy + y * scale + j][ox + x * scale + i] = c
    raw = b"".join(b"\0" + bytes(v for p in row for v in p) for row in img)
    def chunk(t: bytes, d: bytes) -> bytes:
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(img[0]), len(img), 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def main() -> int:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "oled_preview_vi.png")
    frames = [
        ("cooking", Frame().lines(["CÔNG SUẤT", "ĐANG NẤU", "MỨC 05", "THỰC 05", "T 12:30"])),
        ("temp", Frame().lines(["NHIỆT ĐỘ", "SẴN SÀNG", "ĐẶT 120C", "HIỆN  25C", ""])),
        ("settings", Frame().lines(["CÀI ĐẶT", ">NGÔN NGỮ", "", "", "1/14"])),
        ("language", Frame().lines(["NGÔN NGỮ", "", "TIẾNG VIỆT", "", "NHẤN LƯU"])),
        ("menu", Frame().menu(1, "CÔNG SUẤT")),
        ("menu", Frame().menu(5, "BẮT ĐẦU", "HẸN GIỜ")),
        ("menu", Frame().menu(7, "ĐỒNG HỒ")),
        ("wifi", Frame().lines(["CÀI WI-FI", "AP SẴN SÀNG", "MCL02M-1A2B", "192.168.4.1", "MỞ WEB"])),
        ("factory", Frame().lines(["KHÔI PHỤC", "XÓA HẾT", "WI-FI+MK", "GIỮ NÚT GIỮA", "HỦY"])),
        ("warn", Frame().lines(["CẢNH BÁO", "KHÔNG RÕ", "R20 41", "NHẤN", "PHÍM BẤT KỲ"])),
        ("states", Frame().lines(["KHÔNG NỒI", "TẠM DỪNG", "HOÀN TẤT", "ĐANG TẮT", "LỖI"])),
        ("marks", Frame().lines(["ẤẦẨẪẬ ẮẰẲẴẶ", "ẾỀỂỄỆ ỐỒỔỖỘ", "ỚỜỞỠỢ ỨỪỬỮỰ", "ÁÀẢÃẠ ĐƠƯ", "ÝỲỶỸỴ ÍÌỈĨỊ"])),
    ]
    write_png(out, frames)
    print(f"wrote {out} ({len(frames)} screens)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

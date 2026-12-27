#!/usr/bin/env python3
"""Offline localization (EN/RU/ZH/VI), OLED font coverage, layout and README gate."""

from __future__ import annotations

import re
import sys
import unicodedata
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "main"
OUTPUTS = ROOT.parents[1] / "firmware" / "lab" / "ui-test" / "main" / "ui_outputs.c"
README = ROOT.parents[1] / "README.md"
README_EN = ROOT.parents[1] / "README.en.md"


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)
    raise SystemExit(1)


def c_strings(source: str) -> list[str]:
    return re.findall(r'"((?:\\.|[^"\\])*)"', source)


def is_cjk(character: str) -> bool:
    return 0x3400 <= ord(character) <= 0x9FFF


def is_cyrillic(character: str) -> bool:
    return 0x0400 <= ord(character) <= 0x04FF


def static_width(text: str) -> int:
    """Mirror the regular 1x OLED layout: CJK=8px, other glyphs=5px, gap=1px."""
    if not text:
        return 0
    return sum(8 if is_cjk(char) else 5 for char in text) + len(text) - 1


def compact_width(text: str) -> int:
    """Width after the OLED renderer removes inter-glyph gaps to make text fit."""
    return sum(8 if is_cjk(char) else 5 for char in text)


VI_TONES = {"\u0300": "GRAVE", "\u0301": "ACUTE", "\u0309": "HOOK", "\u0303": "TILDE",
            "\u0323": "DOT"}
VI_MARKS = {"\u0302": "CIRC", "\u0306": "BREVE", "\u031b": "HORN"}


def vi_expected(character: str) -> tuple[str, str, str] | None:
    """Unicode decomposition of a Vietnamese letter as (base, mark, tone)."""
    if character in "Đđ":
        return "D", "STROKE", "NONE"
    nfd = unicodedata.normalize("NFD", character.upper())
    if len(nfd) < 2 or not "A" <= nfd[0] <= "Z":
        return None
    mark = next((VI_MARKS[c] for c in nfd[1:] if c in VI_MARKS), "NONE")
    tone = next((VI_TONES[c] for c in nfd[1:] if c in VI_TONES), "NONE")
    return nfd[0], mark, tone


def check_vietnamese(outputs: str) -> None:
    lang_vi = (MAIN / "lang_vi.c").read_text(encoding="utf-8")
    pairs = re.findall(r'\{"((?:\\.|[^"\\])*)", "((?:\\.|[^"\\])*)"\}', lang_vi)
    if len(pairs) < 60:
        fail(f"Vietnamese table looks incomplete ({len(pairs)} entries)")
    allowed_plain = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 :-./?!+>%°")
    for english, vietnamese in pairs:
        rendered = re.sub(r"%[0-9]*[a-z]", "000", vietnamese)
        if rendered != rendered.upper():
            fail(f"Vietnamese string must be upper-case: {vietnamese}")
        for character in rendered:
            if character not in allowed_plain and vi_expected(character) is None:
                fail(f"OLED cannot draw {character!r} in {vietnamese}")
        if compact_width(rendered) > 64:
            fail(f"Vietnamese string exceeds 64px compact: {vietnamese}")

    table = re.search(r"s_vi_extended\[45\] = \{(.*?)\n\};", outputs, re.S)
    if table is None:
        fail("Vietnamese mark table is missing from ui_outputs.c")
    rows = re.findall(r"\{'([A-Z])', VI_MARK_(\w+), VI_TONE_(\w+)\}", table.group(1))
    if len(rows) != 45:
        fail(f"Vietnamese mark table has {len(rows)} rows, expected 45")
    for index, row in enumerate(rows):
        character = chr(0x1EA0 + 2 * index)
        if vi_expected(character) != row:
            fail(f"Vietnamese mark table row {index} ({character}) is {row}, "
                 f"expected {vi_expected(character)}")
    for codepoint in (*range(0xC0, 0xDE), 0x102, 0x110, 0x128, 0x168, 0x1A0, 0x1AF):
        expected = vi_expected(chr(codepoint))
        if expected is None or chr(codepoint) in "ÄÅÆÇËÎÏÐÑÖ×ØÛÜÞ":
            continue
        base, mark, tone = expected
        pattern = rf"\{{'{base}', VI_MARK_{mark}, VI_TONE_{tone}\}}"
        case = re.search(rf"case 0x{codepoint:04x}:[^\n]*{pattern}", outputs)
        if case is None:
            fail(f"vi_decompose() does not map U+{codepoint:04X} {chr(codepoint)}")


def main() -> int:
    ui = (MAIN / "ui_controller.c").read_text(encoding="utf-8")
    display = (MAIN / "display_prod.c").read_text(encoding="utf-8")
    types = (MAIN / "app_types.h").read_text(encoding="utf-8")
    settings = (MAIN / "settings.c").read_text(encoding="utf-8")
    web = (MAIN / "web_server_prod.c").read_text(encoding="utf-8")
    outputs = OUTPUTS.read_text(encoding="utf-8")
    localized_source = ui + "\n" + display

    if "LANG_ZH = 2" not in types or "LANG_VI = 3" not in types:
        fail("Simplified Chinese / Vietnamese are not persisted languages")
    if "settings->language > LANG_VI" not in settings:
        fail("settings validation does not accept Vietnamese")
    if '<option value=2>简体中文</option>' not in web:
        fail("web settings cannot select Simplified Chinese")
    if '<option value=3>Tiếng Việt</option>' not in web:
        fail("web settings cannot select Vietnamese")
    if "(bytes[0] & 0xf0) == 0xe0" not in outputs:
        fail("OLED UTF-8 decoder does not accept three-byte CJK code points")
    if "marquee" in outputs.lower() or "oled_scroll" in outputs.lower():
        fail("moving/scrolling text is forbidden")

    required_phrases = {
        "功率", "温度", "预设", "信息", "启动", "设置", "时钟",
        "语言", "声音", "显示", "延时", "定时器", "恢复出厂",
        "无锅", "完成", "故障", "暂停", "已连接", "未连接",
        "固件", "版本", "功率板", "警告", "未知状态", "按任意键",
        "待启动", "停止",
    }
    missing_phrases = sorted(required_phrases - set(c_strings(localized_source)))
    if missing_phrases:
        fail(f"missing Chinese UI phrases: {', '.join(missing_phrases)}")

    used_codepoints = {
        ord(char)
        for text in c_strings(localized_source)
        for char in text
        if is_cjk(char)
    }
    font_codepoints = {
        int(value, 16)
        for value in re.findall(r"\{0x([0-9A-Fa-f]{4}), \{", outputs)
    }
    missing_glyphs = sorted(used_codepoints - font_codepoints)
    if missing_glyphs:
        fail("missing OLED glyphs: " + "".join(chr(value) for value in missing_glyphs))

    localized_strings = [
        text for text in c_strings(localized_source)
        if any(is_cjk(char) for char in text)
    ]
    overflow = [(text, static_width(text)) for text in localized_strings
                if static_width(text) > 64]
    if overflow:
        fail("static 1x strings exceed 64px: " +
             ", ".join(f"{text}={width}px" for text, width in overflow))

    russian_strings = [
        text for text in c_strings(localized_source)
        if any(is_cyrillic(char) for char in text)
    ]
    russian_overflow = [(text, compact_width(text)) for text in russian_strings
                        if compact_width(text) > 64]
    if russian_overflow:
        fail("Russian strings exceed the compact 64px fallback: " +
             ", ".join(f"{text}={width}px" for text, width in russian_overflow))

    check_vietnamese(outputs)

    forbidden_fallbacks = (
        'tr(language, "VERSION", "ВЕРСИЯ", "VERSION")',
        'tr(lang, "FIRMWARE", "ПРОШИВКА", "FIRMWARE")',
        'tr(lang, "PWR BOARD", "СИЛ ПЛАТА", "PWR BOARD")',
    )
    if any(fallback in localized_source for fallback in forbidden_fallbacks):
        fail("Chinese firmware/version labels still fall back to English")
    if '"WARNING", "UNKNOWN", r20, "PRESS", "ANY KEY"' in display:
        fail("R20 warning is still hard-coded in English")

    readme = README.read_text(encoding="utf-8")
    if not README_EN.is_file():
        fail("README.en.md is missing")
    readme_en = README_EN.read_text(encoding="utf-8")
    if "README.en.md" not in readme or "README.md" not in readme_en:
        fail("README.md and README.en.md must link to each other")
    for name, text in (("README.md", readme), ("README.en.md", readme_en)):
        for phrase in ("0x170000", "idf.ps1", "R28", "TIẾNG VIỆT"):
            if phrase not in text:
                fail(f"{name} does not document {phrase}")
    print(f"LOCALIZATION CHECK: PASS ({len(used_codepoints)} CJK glyphs, "
          f"{len(set(localized_strings))} Chinese strings, "
          f"{len(set(russian_strings))} Russian strings, Vietnamese table, bilingual README, no scrolling)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

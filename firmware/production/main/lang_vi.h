#pragma once

/*
 * Vietnamese UI strings for the 64x48 OLED.
 *
 * The UI keeps calling tr(lang, english, russian, chinese); for LANG_VI the
 * English text is used as the lookup key. Unknown keys fall back to English,
 * so technical labels (WI-FI, IGBT, R21, ...) stay readable.
 */
const char *lang_vi(const char *english);

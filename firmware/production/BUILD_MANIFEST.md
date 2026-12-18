# Build manifest / Bản kê build

Release: **1.0.0** · ESP-IDF 6.0.2 · ESP32, single core (Unicore) · Build date 2026-12-19

The app header embeds compile metadata, so a clean rebuild on another machine may
produce a different SHA-256 with the same size and source.

Header của app chứa thông tin thời điểm biên dịch, nên build lại trên máy khác có thể
ra SHA-256 khác dù cùng kích thước và cùng mã nguồn.

## App image

- File: `build/zcl01m_firmware.bin`
- Size: `916608` bytes (`0xDFC80`)
- SHA-256: `67b3f2d0775c0e1034e5a78825abfcdb65ceccefb4868c116d67bc13085387d6`
- ESP image validation hash: `7202a473f8875c6d675e439ff3fab38c76ae19bfb15e18cec75d11ffb50f292d`
- Target slot: stock `ota_1` at `0x170000`, `0x160000` bytes; image fits with
  `525184` bytes free.

## Offline gates / Kiểm tra

- `idf.py build` (`.\idf.ps1 build`): PASS
- `tests/policy_tests.py`: PASS
- `tests/safety_check.py`: PASS
- `tests/localization_check.py`: PASS

## Hardware validation / Kiểm chứng trên phần cứng (ZCL01M, R28 = 01)

- Boot from `ota_1`, OLED, buttons, Vietnamese UI.
- Mains voltage 221–231 V; NTC/IGBT 32/32 °C cold; hot-air test NTC 48 °C, IGBT ~40 °C.
- POWER mode gear 3, 10, 60, 99 without Start timeout (R21 25/30/60/78); Stop; no-pan
  detection (R20 = 02).
- Boiling water: bottom temperature 72 → 81 °C over three minutes, IGBT 50 °C after Stop.
- TEMPERATURE mode on R28 = 01 boards: not yet validated.

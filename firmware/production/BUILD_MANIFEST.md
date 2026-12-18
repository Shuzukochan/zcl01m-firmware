# Build manifest / Bản kê build

Release: **1.1.1** · ESP-IDF 6.0.2 · `espressif/mqtt` 1.2.0 · ESP32, single core
(Unicore) · Build date 2026-12-19

The app header embeds compile metadata, so a clean rebuild on another machine may
produce a different SHA-256 with the same size and source.

Header của app chứa thông tin thời điểm biên dịch, nên build lại trên máy khác có thể
ra SHA-256 khác dù cùng kích thước và cùng mã nguồn.

## App image

- File: `build/zcl01m_firmware.bin`
- Size: `1035152` bytes (`0xFCB90`)
- SHA-256: `f1a5a2e166d75c33a374cf1535802cedd807beae2a6f41487d5ef91dde6edb0b`
- ESP image validation hash: `4ac94aeb73f1471febe0551aeefa5ad8eb6830044e2936250481bfdfa55ab603`
- Slot size: `0x160000` bytes (`ota_0` or `ota_1`); image fits with `406640` bytes free.

## Changes in 1.1.1 / Thay đổi trong 1.1.1

- Home Assistant: "Có nồi" is unknown while idle; "Đang nấu" uses the running class.

## Changes in 1.1.0 / Thay đổi trong 1.1.0

- Home Assistant over MQTT with discovery; the only remote action is Stop.
- Firmware update over Wi-Fi from the web page, with a crash-loop fallback.

## Offline gates / Kiểm tra

- `idf.py build` (`.\idf.ps1 build`): PASS
- `tests/policy_tests.py`: PASS
- `tests/safety_check.py`: PASS
- `tests/localization_check.py`: PASS

## Hardware validation / Kiểm chứng trên phần cứng (ZCL01M, R28 = 01)

Validated on 1.0.0 (cooking engine unchanged in 1.1.0):

- Boot from `ota_1`, OLED, buttons, Vietnamese UI.
- Mains voltage 221–231 V; NTC/IGBT 32/32 °C cold; hot-air test NTC 48 °C, IGBT ~40 °C.
- POWER mode gear 3, 10, 60, 99 without Start timeout (R21 25/30/60/78); Stop; no-pan
  detection (R20 = 02).
- Boiling water: bottom temperature 72 → 81 °C over three minutes, IGBT 50 °C after Stop.
- TEMPERATURE mode on R28 = 01 boards: not yet validated.
- MQTT: Home Assistant discovery and live values; reconnect after an update.

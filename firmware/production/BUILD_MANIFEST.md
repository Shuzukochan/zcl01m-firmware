# Build manifest / Bản kê build

Release: **1.1.14** · ESP-IDF 6.0.2 · `espressif/mqtt` 1.2.0 · ESP32, single core
(Unicore) · Build date 2026-12-19

The app header embeds compile metadata, so a clean rebuild on another machine may
produce a different SHA-256 with the same size and source.

Header của app chứa thông tin thời điểm biên dịch, nên build lại trên máy khác có thể
ra SHA-256 khác dù cùng kích thước và cùng mã nguồn.

## App image

- File: `build/zcl01m_firmware.bin`
- Size: `1036048` bytes (`0xFCF10`)
- SHA-256: `862a7fb14b690dbfe05b837b1b946e0d41cd5285ccf78220e438383122d51079`
- ESP image validation hash: `b63b4c6c60282cf875f69abeb9d12080c1240c753d2fc658917d94d1525e9207`
- Slot size: `0x160000` bytes (`ota_0` or `ota_1`); image fits with `405744` bytes free.

## Changes in 1.1.14 / Thay đổi trong 1.1.14

- MENU toggles: first press opens the home menu, a second press returns to the POWER screen.
  MENU bật/tắt: bấm lần 1 mở menu chính, bấm lần 2 về màn CÔNG SUẤT.
- Web page without password (owner's choice); changes still need the same-origin CSRF token.
  Trang web không cần mật khẩu (theo lựa chọn của chủ); thao tác thay đổi vẫn cần mã CSRF cùng nguồn.
- Gear 0 and Pause stop the power board fully (silent); resume restarts with the cold ramp. The knob can retarget while gear 0 or its resume is pending.
  Mức 0 và Tạm dừng ngắt hẳn bo công suất (im lặng); nấu tiếp khởi động lại từ đầu. Có thể xoay núm ngay cả khi đang chờ về 0 hoặc chờ nấu tiếp.
- After a session ends (hold-cancel, timer done, fault cleared) the screen returns to POWER at gear 0.
  Khi kết thúc phiên nấu (giữ hủy, hết giờ, xóa lỗi) màn hình về CÔNG SUẤT mức 0.
- Home menu no longer lists POWER (it is the default screen); debug items are hidden from the on-cooker SETUP menu (web page only); the bottom temperature readout is off by default.
  Menu chính bỏ mục CÔNG SUẤT (đã là màn mặc định); các mục gỡ lỗi ẩn khỏi CÀI ĐẶT trên bếp (chỉ chỉnh trên web); mặc định không hiện nhiệt độ đáy nồi.
- Short cooker menu: T°C, Wi-Fi and factory reset (presets removed); every other setting moved to a tidied web page (status tiles, debug folded away). Larger sleep clock.
  Menu trên bếp rút gọn: T°C, Wi-Fi, khôi phục (bỏ cài sẵn); các cài đặt còn lại chỉnh trên trang web đã sắp xếp lại (ô trạng thái, gỡ lỗi thu gọn). Đồng hồ khi ngủ chữ to.
- The POWER gear blinks while selected but not cooking and turns steady once cooking starts.
  Số mức lửa nhấp nháy khi mới chọn mà chưa nấu, đứng yên khi bắt đầu nấu.
- T°C on R28=01 boards: phase hysteresis 8 °C; hold restarts only 2 °C below target after 15 s off (no start/stop chatter). Screen stays on while cooking by default.
  T°C trên bo R28=01: độ trễ chuyển giai đoạn 8 °C; khi giữ nhiệt chỉ đun lại khi thấp hơn mức đặt 2 °C và đã nghỉ 15 giây (không bật tắt liên tục). Mặc định giữ màn hình sáng khi nấu.

## Changes in 1.1.6 / Thay đổi trong 1.1.6

- Power-up and wake open the POWER screen at gear 0: turn the knob, press the centre button to cook; gear 0 does not start.
  Khi cắm điện và khi thức dậy, bếp vào thẳng màn CÔNG SUẤT mức 0: xoay núm, bấm nút giữa để nấu; mức 0 không bật bếp.

## Changes in 1.1.5 / Thay đổi trong 1.1.5

- MENU key opens the home menu and never stops heating; hold the centre button (or touch both keys) to cancel.
  Phím MENU mở menu chính, không bao giờ dừng nấu; giữ nút giữa (hoặc chạm cả hai phím) để huỷ.

## Changes in 1.1.4 / Thay đổi trong 1.1.4

- Louder sounds: notes below 2.5 kHz are raised by octaves into the buzzer's loud band (~4 kHz).
  Âm thanh to hơn: nốt dưới 2,5 kHz được nâng quãng tám lên vùng loa kêu to (~4 kHz).
- Touch keys: GPIO18 is sampled with the internal pull-up so the ZCL01M selects I2C touch.
  Phím cảm ứng: đọc GPIO18 có kéo lên để ZCL01M chọn đúng kiểu I2C.

## Changes in 1.1.3 / Thay đổi trong 1.1.3

- Web page: touch-key raw codes and a speaker frequency test (diagnostics).
  Trang web: hiện mã phím cảm ứng thô và thử loa theo tần số (chẩn đoán).

## Changes in 1.1.2 / Thay đổi trong 1.1.2

- Cold mains power-up: wait up to 10 s for the power board before latching E09 (BOOT I2C).
  Bật điện từ trạng thái tắt hẳn: chờ bo công suất tối đa 10 giây rồi mới báo E09.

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

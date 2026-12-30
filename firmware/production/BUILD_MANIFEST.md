# Build manifest / Bản kê build

Release: **1.1.16** · ESP-IDF 6.0.2 · `espressif/mqtt` 1.2.0 · ESP32, single core
(Unicore) · Build date 2026-12-30

The app header embeds compile metadata, so a clean rebuild on another machine may
produce a different SHA-256 with the same size and source.

Header của app chứa thông tin thời điểm biên dịch, nên build lại trên máy khác có thể
ra SHA-256 khác dù cùng kích thước và cùng mã nguồn.

## App image

- File: `build/zcl01m_firmware.bin`
- Size: `1037648` bytes (`0xFD550`)
- SHA-256: `63164a1d7789bd54263c64d4a244bf2d793e6b48ed3a20956cb63a0e9335c732`
- ESP image validation hash: `22f688306015dbbccfad97ed04d52473bbb48887f76f21bbcafb2e790e6dd5b6`
- Slot size: `0x160000` bytes (`ota_0` or `ota_1`); image fits with `404144` bytes free.

## Changes in 1.1.16 / Thay đổi trong 1.1.16

- Smart Setup AP (`ZCL01M-SETUP-xxxx`): automatically switches to `WIFI_MODE_STA` (AP off) once connected to home Wi-Fi; starts in STA-only mode when credentials are saved, auto-opens fallback AP if STA cannot connect for 30 s, and can be opened manually for 10 min via `MENU → WI-FI → SETUP`.
  Điểm phát cài đặt thông minh (`ZCL01M-SETUP-xxxx`): tự tắt AP (chuyển sang `WIFI_MODE_STA`) ngay khi kết nối Wi-Fi nhà; khi đã lưu Wi-Fi chỉ bật lại AP dự phòng nếu mất mạng quá 30 giây hoặc khi mở thủ công `MENU → WI-FI → CÀI ĐẶT` (tự tắt sau 10 phút).
- Faster knob & heating response:
  - Event-driven OLED wakeup (`ulTaskNotifyTake`) removes up to 250 ms display lag on knob turns, plus frame-diff skipping in `oled_flush()` avoids redundant SPI transfers.
  - `advance_ramp()` now runs before command transmission, cutting 500 ms latency on gear changes; `PB_TRANSITION_RESUME` keeps in-flight startup when turning within the same topology cold-start gear.
  - `T°C` mode now allows knob retargeting during `ACTIVE_ZERO`/`RESUME` transitions and no longer blocks an explicit user setpoint increase behind the 15 s hold off-timer.
  - Shorter encoder wake guard (400 ms), drained UI input batching before render, and change-driven LED updates in `indicators.c`.
  Tối ưu độ nhạy vặn núm & hiệu năng: đánh thức OLED tức thì thay vì trễ 250 ms, bỏ gửi SPI/LED thừa khi không đổi, tăng tốc ramp công suất sớm hơn 500 ms, không nuốt thao tác hay chặn 15 giây khi chủ động vặn tăng nhiệt độ đặt ở chế độ T°C.

## Changes in 1.1.15 / Thay đổi trong 1.1.15

- Issue #1: Manual Pause and untimed POWER gear 0 now automatically stop the cooking session after 5 minutes (instead of 2 hours / 8 hours) so lifting the pot while paused no longer leaves the cooker hanging indefinitely.
  Issue #1: Tạm dừng và mức công suất 0 (không hẹn giờ) tự động kết thúc phiên nấu sau 5 phút (thay vì 2 giờ / 8 giờ), tránh tình trạng nhấc nồi ra khi đang tạm dừng bị treo màn hình.
- Issue #2: Fixed false `EPB` faults when lifting or returning a pot at high gear (e.g. gear 99) on ZCL01M (`R28 = 01`) boards:
  - Full-stop zero output (`MCL02M_ZERO_OUTPUT_FULL_STOP`) now resets `s_heating_session_established` and grants the full 8-second Start confirmation window to Resume / Pan-Return-Resume transitions.
  - Derived legacy `R26` is refreshed immediately when `R21` is read in the same heartbeat cycle (removing 500 ms stale lag).
  - If a Resume or Pan-Return transition times out while `R20 = 0x02` (no pan), the controller returns to `NO_PAN` instead of latching `EPB`, and any transition timeout is recorded in `start_incident` for diagnostics.
  Issue #2: Sửa lỗi báo nhầm `EPB` khi nhấc/đặt lại nồi ở mức cao (như mức 99) trên bo ZCL01M (`R28 = 01`): cấp đủ 8 giây xác nhận cho Resume/Pan-Return sau khi ngắt hẳn bo, cập nhật `R26` ngay trong cùng chu kỳ đọc `R21`, và quay về `NO_PAN` thay vì báo lỗi `EPB` nếu hết thời gian chuyển tiếp khi `R20 = 0x02`.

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

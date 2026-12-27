# ZCL01M Firmware

Firmware tùy biến cho **bếp từ Xiaomi Mijia ZCL01M** (`chunmi.ihcooker.yuenan-`, bản Việt Nam gốc không có Wi-Fi) — giao diện **TIẾNG VIỆT**, Wi-Fi, Home Assistant (MQTT) và cập nhật OTA.

Custom firmware for the **Xiaomi Mijia ZCL01M induction cooker** — Vietnamese UI, Wi-Fi web panel, Home Assistant (MQTT), and Wi-Fi OTA updates.

[Tiếng Việt](#tiếng-việt) · [English](#english) · [Build Manifest](firmware/production/BUILD_MANIFEST.md)

> [!CAUTION]
> **Không liên quan tới Xiaomi hay Chunmi.** Firmware chạy trên thiết bị điện lưới — bạn tự chịu trách nhiệm khi sử dụng.
> **Tuyệt đối không nối máy tính/USB-UART vào bo điều khiển khi bếp đang cắm điện lưới** (mass có thể mang điện áp lưới). Chỉ nạp qua dây khi đã rút bo điều khiển khỏi bo công suất hoặc qua mạch cách ly USB (ADuM3160).

---

## Tiếng Việt

### Tính năng chính

- **Giao diện OLED đủ dấu tiếng Việt** (hỗ trợ thêm Anh, Nga, Trung; mặc định **TIẾNG VIỆT**), màn hình sáng khi nấu và đồng hồ chữ to khi ngủ.
- **2 chế độ nấu:** Công suất (`0–99`) và Nhiệt độ (`40–190 °C`, giữ nhiệt ổn định trên bo `R28 = 01`).
- **Tiện ích & an toàn:** Hẹn giờ nấu (phím `TIMER`), tự ngắt chương trình sau **5 phút** khi Tạm dừng hoặc để mức `0` (im lặng hoàn toàn), phát hiện không nồi, cắt quá nhiệt IGBT/đáy nồi, luôn khởi động ở trạng thái Dừng.
- **Trang web nội bộ & Wi-Fi:** Xem thông số trực tiếp, chỉnh cài đặt và cập nhật firmware OTA. **Không thể bật hay tăng lửa từ xa** — chỉ điều khiển bằng nút trên bếp.
- **Home Assistant (MQTT):** Tự nhận thiết bị `Bếp từ ZCL01M` (14 thực thể: trạng thái, nhiệt độ đáy nồi/IGBT, điện áp, mức lửa, hẹn giờ, lỗi, có nồi, đang nấu và nút **Dừng nấu**).
- **An toàn cập nhật OTA:** Ghi vào phân vùng không chạy (`ota_0`/`ota_1`), tự quay về bản trước nếu khởi động lỗi 3 lần liên tiếp.

### Cách dùng nhanh

- **Nấu:** Khởi động vào thẳng màn Công suất mức `0`. Xoay núm chọn mức (số nhấp nháy khi chưa nấu) rồi bấm nút giữa để bật.
- **Khi đang nấu:** Bấm nút giữa = Tạm dừng / Nấu tiếp (tự tắt sau 5 phút) · Giữ nút giữa = Dừng hẳn · Xoay núm = Đổi mức (mức `0` không hẹn giờ cũng tự tắt sau 5 phút).
- **Phím cảm ứng:** `TIMER` mở hẹn giờ · `MENU` bật/tắt menu (`NHIỆT ĐỘ`, `WI-FI`, `KHÔI PHỤC`) · Chạm cả 2 phím = Hủy.
- **Cài Wi-Fi:** `MENU → WI-FI → BẬT` → kết nối vào AP `ZCL01M-SETUP-xxxx` (mật khẩu mặc định `12345678`, xem trong mục `MẬT KHẨU`) → mở `http://192.168.4.1` nhập Wi-Fi **2,4 GHz**. Xem IP mới tại `WI-FI → TRẠNG THÁI`.
- **Home Assistant (MQTT):** Mở IP của bếp trên trình duyệt → mục **Home Assistant** → nhập `mqtt://<IP>:1883`, tài khoản và mật khẩu Mosquitto → **Lưu MQTT**.
- **Cập nhật OTA:** Mở IP của bếp → mục **Cập nhật firmware** → chọn `firmware/production/build/zcl01m_firmware.bin` → **Cập nhật** (chỉ cho phép khi bếp đang nghỉ).

### Build & nạp firmware lần đầu

Yêu cầu **ESP-IDF 6.0.2** (mặc định tại `C:\esp\v6.0.2\esp-idf`) và **Python 3.13**:

```powershell
# Cài ESP-IDF 6.0.2 (chỉ làm 1 lần)
git clone -b v6.0.2 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git C:\esp\v6.0.2\esp-idf
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install --targets esp32
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install-python-env

# Build & chạy kiểm tra offline (file kết quả phải < 0x160000 byte)
.\idf.ps1 build
py firmware\production\tests\policy_tests.py
py firmware\production\tests\safety_check.py
py firmware\production\tests\localization_check.py
```

<details>
<summary><b>Sao lưu flash gốc & nạp qua dây UART (lần đầu / khôi phục bản gốc)</b></summary>

1. **Sao lưu toàn bộ flash 16 MB (bắt buộc, giữ riêng tư):** vào chế độ download (giữ `IO0` xuống `GND`, chích `EN` xuống `GND` ~1s rồi thả `IO0`) và đọc 2 lần so SHA-256:
   ```powershell
   py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup1.bin
   py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup2.bin
   Get-FileHash backup1.bin, backup2.bin -Algorithm SHA256
   ```
2. **Nạp lần đầu vào `ota_1` (`0x170000`)** — giữ nguyên firmware gốc ở `ota_0` (`0x10000`), không dùng `idf.py flash`:
   ```powershell
   py firmware\lab\ui-test\tools\make_ota_select_entry.py otadata_seq2.bin --sequence 2
   py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0xE000 otadata_seq2.bin 0x170000 firmware\production\build\zcl01m_firmware.bin
   ```
   *(Lưu ý: lần cập nhật **OTA đầu tiên qua Wi-Fi** sẽ ghi đè `ota_0`; sau đó chỉ về lại firmware gốc bằng file `backup1.bin`.)*
3. **Quay lại firmware gốc** (nếu `ota_0` chưa bị OTA ghi đè):
   ```powershell
   py -m esptool --chip esp32 --port COM8 --before no-reset erase-region 0xE000 0x1000
   ```

</details>

<details>
<summary><b>Phần cứng (ESP-WROOM-32D), sơ đồ chân nạp & thanh ghi bo công suất (R28)</b></summary>

| Kết nối | Tín hiệu / GPIO ESP32 |
|---|---|
| Bo công suất (I²C `0x2A`) | SDA 13, SCL 15, 5V, GND |
| Bảng phím / LED | STB 17, CLK 16, SDN 4 |
| Núm xoay | S1 34, KA 5, KB 14 |
| Phím cảm ứng (I²C `0x12`/`0x13`) | SDA 19, SCL 18 |
| Màn OLED (SPI) | CS 0, SCLK 25, MOSI 27, RESET 26, D/C 33 |
| Còi | GPIO 23 |

- **Chân nạp ESP-WROOM-32D** (ăng-ten hướng lên, bước 1,27 mm): `GND` (1/38), `3V3` (2), `EN` (3), `IO0` (25), `RXD0` (34), `TXD0` (35).
- **Bo công suất ZCL01M (`R28 = 01`):** `R23`/`R24` (IGBT / đáy nồi) trả trực tiếp theo °C (khác đời `R28 > 2` dùng bảng tra NTC), `R22` = điện áp − 50, `R20` = trạng thái (`00` bình thường, `02` không nồi). Vì `R26` luôn bằng `00` trên đời bo này, firmware suy ra xác nhận công suất từ tải `R21` (`>= 18` khi đang ra lệnh bật).

</details>

---

## English

### Features

- **Multilingual OLED UI:** English, Russian, Chinese and Vietnamese (**TIẾNG VIỆT** default, full diacritics), screen-on while cooking, large sleep clock.
- **Cooking modes:** Power (`0–99`) and Temperature (`40–190 °C`, tuned for `R28 = 01` boards).
- **Safety & daily use:** Cooking timer (`TIMER` key), silent Pause & untimed gear-0 with **5-minute** auto-stop, no-pan detection, IGBT/bottom temperature cutoffs, Stop on boot.
- **Local Web UI & Wi-Fi:** Status, settings, and Wi-Fi OTA updates with 3-crash rollback. **Heating can only be started or adjusted with the cooker's physical controls.**
- **Home Assistant (MQTT):** Auto-discovery under `Bếp từ ZCL01M` (state, temperatures, voltage, gear, timer, fault, load `R21`, heating/pan binary sensors, and a Stop-only button via `zcl01m/command`).

### Quick Use

- **Cook:** Boots to Power gear `0` (blinks while idle). Turn knob and press centre to start.
- **While cooking:** Short press = Pause/Resume (auto-stops after 5 min) · Long press = Stop · Turn knob = Adjust gear (gear `0` without timer also auto-stops after 5 min).
- **Touch keys:** `TIMER` opens timer · `MENU` toggles menu (`T°C`, `WI-FI`, `FACTORY`) · Both keys = Cancel.
- **Wi-Fi & MQTT:** Enable via `MENU → WI-FI → ON`, join `ZCL01M-SETUP-xxxx` (default password `12345678`), open `http://192.168.4.1` to configure 2.4 GHz Wi-Fi, then open the cooker's LAN IP to configure MQTT (`mqtt://<host>:1883`) or upload OTA `.bin` files.

### Build & Flash

Requires **ESP-IDF 6.0.2** (`C:\esp\v6.0.2\esp-idf`) and **Python 3.13**:

```powershell
.\idf.ps1 build
py firmware\production\tests\policy_tests.py
py firmware\production\tests\safety_check.py
py firmware\production\tests\localization_check.py
```

The built image `firmware\production\build\zcl01m_firmware.bin` must stay below `0x160000` bytes. First UART install writes the boot entry at `0xE000` and the app to `ota_1` at `0x170000` (never use `idf.py flash`, and always back up the full 16 MB stock flash first — see the collapsible guide above). Subsequent updates can be uploaded over Wi-Fi from the cooker's web page.

### License

MIT — see [LICENSE](LICENSE).

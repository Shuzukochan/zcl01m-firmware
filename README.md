# ZCL01M Firmware

Custom firmware for the **Xiaomi Mijia ZCL01M induction cooker** (Vietnamese
market model, `chunmi.ihcooker.yuenan-`, no Wi-Fi in the stock firmware).

Firmware tùy biến cho **bếp từ Xiaomi Mijia ZCL01M** (bản bán ở Việt Nam,
`chunmi.ihcooker.yuenan-`, firmware gốc không có Wi-Fi).

[English](#english) · [Tiếng Việt](#tiếng-việt)

> **Not affiliated with Xiaomi or Chunmi.** "Xiaomi" and "Mijia" are trademarks of
> their owners. This firmware runs on mains-powered cooking equipment. You use it
> entirely at your own risk.
>
> **Không liên quan tới Xiaomi hay Chunmi.** "Xiaomi", "Mijia" là thương hiệu của
> chủ sở hữu tương ứng. Firmware này chạy trên thiết bị nấu dùng điện lưới. Bạn tự
> chịu hoàn toàn rủi ro khi sử dụng.

---

## English

### What it does

| Feature | Details |
|---|---|
| Languages | English, Russian, Chinese and **Vietnamese** (OLED glyphs with full Vietnamese diacritics) |
| Cooking modes | POWER (gear 0–99) and TEMPERATURE (40–190 °C) |
| Timers | Cooking timer on the TIMER key, clock synchronised over the network (large clock while asleep) |
| Wi-Fi | Setup access point and a local web page (Vietnamese) for status and settings |
| Home Assistant | MQTT with automatic discovery: state, temperatures, voltage, gear, timer, fault, and a Stop button |
| Updates | Firmware update over Wi-Fi from the web page, with automatic fallback after three crash resets |
| Safety | Interface-side IGBT and bottom-temperature cutoffs, no-pan detection, run-time limit, cooking lease, Stop on boot |
| Power board | Supports both power-board families: `R28 > 2` (lookup-table NTC) and the older `R28 <= 2` boards used in the ZCL01M |

The web page shows status and edits settings and presets only. **Heating can only
be started, changed or stopped with the cooker's own buttons.**

### Hardware

The interface board (knob, OLED, buzzer) uses an **ESP-WROOM-32D** (ESP32
rev 1, single core, 16 MB flash). It talks to the power board over I²C.

**Connectors**

| Connector | Signals | ESP32 GPIO |
|---|---|---|
| Power board | `SDA`, `SCL`, `5V`, `GND` | SDA 13, SCL 15, address `0x2A` |
| Key / LED panel | `STB`, `CLK`, `SDN`, `5V` | 17, 16, 4 |
| Rotary encoder | `GND`, `S1`, `KA`, `KB` | S1 34, KA 5, KB 14 |
| Touch I²C | — | SDA 19, SCL 18 |
| OLED (SPI) | CS, SCLK, MOSI, RESET, D/C | 0, 25, 27, 26, 33 |
| Buzzer | — | 23 |

**ESP-WROOM-32D pins used for flashing** (top view, antenna up; pin 1 is top-left)

| Signal | Module pin |
|---|---|
| GND | 1 or 38 |
| 3V3 | 2 |
| EN | 3 |
| IO0 (boot) | 25 (bottom of the right edge) |
| RXD0 | 34 |
| TXD0 | 35 |

The pins are 1.27 mm apart. Use thin enamelled or wire-wrap wire, flux and a fine
tip, then check each joint for shorts against its neighbours.

### Safety first

- **Never connect a computer to the interface board while the cooker is on mains.**
  The low-voltage ground may be at mains potential. Flash only with the interface
  board **unplugged from the power board** and powered from 5 V, or through a
  verified galvanically isolated USB link (ADuM3160 class).
- Do the first heating tests with a pot of water, stay at the cooker, and keep a
  hand on the plug.
- Never write the bootloader, partition table, `ota_0`, NVS or eFuses.

### 1. Back up the stock flash (required)

Any USB-UART adapter with 3.3 V logic works. An ESP32 DevKit can be used as the
adapter: tie the DevKit's own **EN to its own GND** so its ESP32 stays in reset, then
wire **DevKit TX → TXD0** and **DevKit RX → RXD0** (straight, not crossed), GND to
GND, and DevKit **VIN/5V → the 5V pin of the power-board connector**.

Enter download mode: hold **IO0** low, pulse **EN** low for about a second, wait
one to two seconds, then release IO0.

```powershell
pip install esptool
py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup1.bin
py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup2.bin
Get-FileHash backup1.bin, backup2.bin -Algorithm SHA256
```

Both hashes must match. Keep the backups private: they contain device keys.

### 2. Build

Requirements: **ESP-IDF 6.0.2** (for example in `C:\esp\v6.0.2\esp-idf`) and
Python 3.13.

```powershell
git clone -b v6.0.2 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git C:\esp\v6.0.2\esp-idf
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install --targets esp32
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install-python-env
.\idf.ps1 build
```

`idf.ps1` loads the ESP-IDF environment and builds `firmware\production`. The image
is `firmware\production\build\zcl01m_firmware.bin` and must stay below `0x160000`
bytes.

Offline checks (run after every build):

```powershell
py firmware\production\tests\policy_tests.py
py firmware\production\tests\safety_check.py
py firmware\production\tests\localization_check.py
```

### 3. Flash

The stock layout has two app slots: `ota_0` at `0x10000` (stock firmware, never
touched) and `ota_1` at **`0x170000`**. This firmware goes into `ota_1`. A second
`otadata` entry at `0xE000` tells the bootloader to start `ota_1`.

Create the boot-select entry once:

```powershell
py firmware\lab\ui-test\tools\make_ota_select_entry.py otadata_seq2.bin --sequence 2
```

First install (entry + app):

```powershell
py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0xE000 otadata_seq2.bin 0x170000 firmware\production\build\zcl01m_firmware.bin
```

Updates (app only):

```powershell
py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0x170000 firmware\production\build\zcl01m_firmware.bin
```

Never use `idf.py flash`: it would also write the bootloader and partition table.

### 4. Return to the stock firmware

Erase the boot-select entry; the cooker starts the untouched stock firmware in
`ota_0` again:

```powershell
py -m esptool --chip esp32 --port COM8 --before no-reset erase-region 0xE000 0x1000
```

The full backup from step 1 restores everything if ever needed.

### 5. First use

1. Unplug the computer, reconnect the power board, close the housing, plug in.
2. The cooker starts in Vietnamese (**TIẾNG VIỆT**, changeable on the web page) on
   the **POWER** screen at gear 0: turn the knob
   to a gear (the number blinks while not cooking) and press the centre button.
3. While cooking: centre button = pause / resume, hold centre = stop,
   knob = change gear (gear 0 keeps the session but stops heating).
4. **TIMER** key: cooking timer. **MENU** key: menu, press again to return to POWER.
   The cooker menu only holds **T°C**, **WI-FI** and **FACTORY**;
   every other setting (language, sound, screen, sleep, time zone) is on the web page.

### 6. Wi-Fi and web page

1. **MENU → WI-FI → POWER → ON**. The cooker opens the access point
   `ZCL01M-SETUP-xxxx` (password shown under **PASSWORD**, default `12345678`).
2. Join it with a phone and open `http://192.168.4.1`.
3. The page opens directly, there is no login. Changes are protected against
   other web sites by a same-origin token, not by a password.
4. Enter your home Wi-Fi (**2.4 GHz only**) and press **Lưu và kết nối**.
5. **WI-FI → STATUS** shows the cooker's address on your network
   (for example `192.168` / `.31.236`). Open it in a browser on the same network.

Wi-Fi and settings are cleared with **MENU → FACTORY**
(hold the centre button).

### 7. Home Assistant (MQTT)

1. In Home Assistant, install the **Mosquitto broker** add-on and the **MQTT**
   integration, and create a user for the cooker.
2. On the cooker's web page, section **Home Assistant (MQTT)**, enter the broker
   (for example `mqtt://192.168.31.10:1883`), user and password, then **Lưu MQTT**.
3. The cooker appears as **Bếp từ ZCL01M** under the MQTT integration.

| Entity | Content |
|---|---|
| Trạng thái, Chế độ, Lỗi | cooking state, mode, fault |
| Nhiệt độ đáy nồi, Nhiệt độ IGBT, Điện áp | sensors |
| Mức lửa đặt / thực, Nhiệt độ đặt, Hẹn giờ còn lại | sensors |
| Đang nấu, Có nồi | binary sensors |
| Dừng nấu | button |

Topics: `zcl01m/state` (JSON), `zcl01m/status` (`online`/`offline`),
`zcl01m/command` (accepts only `STOP`). Heating cannot be started remotely.

### 8. Update over Wi-Fi (OTA)

1. Build the new firmware (`.\idf.ps1 build`).
2. On the web page, section **Cập nhật firmware**, choose
   `firmware\production\build\zcl01m_firmware.bin` and press **Cập nhật**.
3. The cooker verifies the image, switches slots and restarts after about 10 s.

Rules: updates are refused while cooking, and only images named
`zcl01m_firmware` are accepted. The image goes into the slot that is not running.
**The first OTA update overwrites the stock Xiaomi firmware in `ota_0`** (the web
page asks for confirmation); the stock firmware can then only be restored from the
flash backup over UART. If a new image crashes three times in a row, the cooker
switches back to the previous slot.

### Power-board notes

| Register | Meaning |
|---|---|
| `R20` | status; `00` normal, `02` no pan |
| `R21` | load feedback; on ZCL01M boards about 10 idle, 25 at gear 3, 30 at gear 10, 60 at gear 56, 78 at gear 99 |
| `R22` | mains voltage − 50 |
| `R23` / `R24` | IGBT / bottom temperature |
| `R26` | output acknowledgement (`01` restricted, `02` full) |
| `R28` | board type: `> 2` lookup-table NTC; `<= 2` direct °C |

ZCL01M power boards report `R28 = 01`. On these boards `R23`/`R24` are already in
°C and `R26` always stays `00`. The firmware therefore derives the output
acknowledgement from `R21`: output is treated as active only while it is commanded
**and** `R21 >= 18`. A board that does not really deliver power still ends in a
Start timeout (`EST`) and stops.

### Status

| Item | State |
|---|---|
| Boot, OLED, buttons, Vietnamese UI | tested |
| Voltage, NTC and IGBT readings (R28 = 01) | tested cold, with hot air and while boiling |
| POWER mode gear 3–99, Stop, no-pan detection | tested |
| TEMPERATURE mode on R28 = 01 boards | tested with water at 60 and 70 °C: reaches the target, holds within 2 °C; frying temperatures (160–190 °C) not yet tested |
| Home Assistant (MQTT) | tested: discovery, live values, reconnect after update |
| Updates over Wi-Fi (OTA) | tested: every release from 1.1.1 to 1.1.12, alternating `ota_0` / `ota_1` |
| Cold mains power-up | tested: no E09 since 1.1.2 |
| Touch keys TIMER / MENU (I²C, codes `0x12` / `0x13`) | tested: TIMER opens the timer, MENU toggles menu / POWER |
| Pause / resume, pan lifted and returned, gear 0 and back, timer end, hold-cancel | tested (1.1.8–1.1.12): pause and gear 0 fully stop the board (silent) |
| Long cook at gear 99 | tested 5.5 min after a 15 min session: IGBT levels off at 57–58 °C (cutoff 98 °C) |

### License

MIT – see [LICENSE](LICENSE).

---

## Tiếng Việt

### Tính năng

| Tính năng | Chi tiết |
|---|---|
| Ngôn ngữ | Anh, Nga, Trung và **Tiếng Việt** (màn OLED hiển thị đủ dấu tiếng Việt) |
| Chế độ nấu | CÔNG SUẤT (mức 0–99) và NHIỆT ĐỘ (40–190 °C) |
| Hẹn giờ | Hẹn giờ nấu bằng phím TIMER, đồng hồ tự đồng bộ qua mạng (đồng hồ chữ to khi bếp ngủ) |
| Wi-Fi | Điểm phát để cài đặt và trang web nội bộ (tiếng Việt): xem trạng thái và cài đặt |
| Home Assistant | MQTT tự nhận thiết bị: trạng thái, nhiệt độ, điện áp, mức lửa, hẹn giờ, lỗi và nút Dừng |
| Cập nhật | Cập nhật firmware qua Wi-Fi trên trang web, tự quay về bản trước nếu bản mới lỗi 3 lần liên tiếp |
| An toàn | Cắt khi IGBT hoặc đáy nồi quá nóng, phát hiện không có nồi, giới hạn thời gian chạy, khởi động luôn ở trạng thái Dừng |
| Bo công suất | Hỗ trợ cả hai đời bo: `R28 > 2` (bảng tra NTC) và bo đời cũ `R28 <= 2` dùng trong ZCL01M |

Trang web chỉ để xem và cài đặt. **Bật, đổi mức lửa và tắt bếp chỉ làm được bằng
nút trên bếp.**

### Phần cứng

Bo điều khiển (núm xoay, màn OLED, còi) dùng module **ESP-WROOM-32D** (ESP32 rev 1,
1 nhân, flash 16 MB), nói chuyện với bo công suất qua I²C.

**Các connector**

| Connector | Tín hiệu | GPIO ESP32 |
|---|---|---|
| Bo công suất | `SDA`, `SCL`, `5V`, `GND` | SDA 13, SCL 15, địa chỉ `0x2A` |
| Bảng phím / LED | `STB`, `CLK`, `SDN`, `5V` | 17, 16, 4 |
| Núm xoay | `GND`, `S1`, `KA`, `KB` | S1 34, KA 5, KB 14 |
| I²C cảm ứng | — | SDA 19, SCL 18 |
| OLED (SPI) | CS, SCLK, MOSI, RESET, D/C | 0, 25, 27, 26, 33 |
| Còi | — | 23 |

**Chân ESP-WROOM-32D dùng để nạp** (nhìn từ trên, ăng-ten hướng lên; chân 1 ở góc
trên bên trái)

| Tín hiệu | Chân module |
|---|---|
| GND | 1 hoặc 38 |
| 3V3 | 2 |
| EN | 3 |
| IO0 (boot) | 25 (chân dưới cùng cạnh phải) |
| RXD0 | 34 |
| TXD0 | 35 |

Bước chân 1,27 mm. Dùng dây đồng tráng men hoặc dây wire-wrap mảnh, có flux, mũi
hàn nhọn; hàn xong đo thông mạch để chắc không chạm chân bên cạnh.

### An toàn trước hết

- **Không bao giờ nối máy tính vào bo điều khiển khi bếp đang cắm điện lưới.** Mass
  của bo có thể mang điện áp lưới. Chỉ nạp khi bo điều khiển **đã rút khỏi bo công
  suất** và được cấp 5 V riêng, hoặc qua mạch cách ly USB đã kiểm chứng (loại
  ADuM3160).
- Lần nấu thử đầu tiên dùng nồi nước, đứng cạnh bếp, tay để sẵn ở phích cắm.
- Không bao giờ ghi bootloader, bảng phân vùng, `ota_0`, NVS hay eFuse.

### 1. Sao lưu flash gốc (bắt buộc)

Dùng adapter USB-UART mức 3,3 V bất kỳ. Có thể dùng bo ESP32 DevKit làm adapter:
nối **EN của DevKit với GND của chính nó** để ESP32 trên DevKit luôn bị giữ reset,
rồi nối **TX DevKit → TXD0**, **RX DevKit → RXD0** (nối thẳng, không đấu chéo),
GND với GND, và **VIN/5V DevKit → chân 5V ở connector bo công suất**.

Vào chế độ nạp: giữ **IO0** ở GND, chạm **EN** xuống GND khoảng 1 giây, đợi 1–2 giây
rồi thả IO0.

```powershell
pip install esptool
py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup1.bin
py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup2.bin
Get-FileHash backup1.bin, backup2.bin -Algorithm SHA256
```

Hai mã băm phải giống nhau. Giữ bản sao lưu riêng tư: trong đó có khóa của thiết bị.

### 2. Build

Cần **ESP-IDF 6.0.2** (ví dụ tại `C:\esp\v6.0.2\esp-idf`) và Python 3.13.

```powershell
git clone -b v6.0.2 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git C:\esp\v6.0.2\esp-idf
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install --targets esp32
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install-python-env
.\idf.ps1 build
```

`idf.ps1` nạp môi trường ESP-IDF và build `firmware\production`. File kết quả là
`firmware\production\build\zcl01m_firmware.bin`, phải nhỏ hơn `0x160000` byte.

Kiểm tra sau mỗi lần build:

```powershell
py firmware\production\tests\policy_tests.py
py firmware\production\tests\safety_check.py
py firmware\production\tests\localization_check.py
```

### 3. Nạp firmware

Flash gốc có hai vùng app: `ota_0` tại `0x10000` (firmware gốc, không bao giờ đụng
tới) và `ota_1` tại **`0x170000`**. Firmware này nạp vào `ota_1`. Một bản ghi
`otadata` thứ hai tại `0xE000` báo cho bootloader khởi động `ota_1`.

Tạo bản ghi chọn khởi động (làm một lần):

```powershell
py firmware\lab\ui-test\tools\make_ota_select_entry.py otadata_seq2.bin --sequence 2
```

Lần nạp đầu (bản ghi + firmware):

```powershell
py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0xE000 otadata_seq2.bin 0x170000 firmware\production\build\zcl01m_firmware.bin
```

Các lần cập nhật sau (chỉ firmware):

```powershell
py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0x170000 firmware\production\build\zcl01m_firmware.bin
```

Không dùng `idf.py flash`: lệnh này ghi đè cả bootloader và bảng phân vùng.

### 4. Quay lại firmware gốc

Xóa bản ghi chọn khởi động; bếp sẽ chạy lại firmware gốc còn nguyên ở `ota_0`:

```powershell
py -m esptool --chip esp32 --port COM8 --before no-reset erase-region 0xE000 0x1000
```

Bản sao lưu ở bước 1 khôi phục được toàn bộ nếu cần.

### 5. Dùng lần đầu

1. Rút máy tính ra, cắm lại bo công suất, lắp vỏ, cắm điện.
2. Bếp khởi động bằng tiếng Việt, vào thẳng màn **CÔNG SUẤT** mức 0: xoay núm chọn
   mức (số nhấp nháy khi chưa nấu) rồi bấm nút giữa để nấu.
3. Khi đang nấu: bấm nút giữa = tạm dừng / nấu tiếp, giữ nút giữa = dừng hẳn,
   xoay núm = đổi mức (về 0 thì vẫn giữ phiên nấu nhưng ngừng ra lửa).
4. Phím **TIMER**: hẹn giờ nấu. Phím **MENU**: mở menu, bấm lại để về màn CÔNG SUẤT.
   Menu trên bếp chỉ còn **T°C**, **WI-FI** và **KHÔI PHỤC**; các cài
   đặt khác (ngôn ngữ, âm thanh, màn hình, giờ ngủ, múi giờ) chỉnh trên trang web.

### 6. Wi-Fi và trang web

1. **MENU → WI-FI → BẬT**. Bếp phát Wi-Fi `ZCL01M-SETUP-xxxx` (mật khẩu xem ở
   mục **MẬT KHẨU**, mặc định `12345678`).
2. Dùng điện thoại kết nối vào và mở `http://192.168.4.1`.
3. Trang mở ra là dùng được ngay, không cần đăng nhập. Các thao tác thay đổi được
   bảo vệ khỏi trang web lạ bằng mã cùng nguồn, không dùng mật khẩu.
4. Nhập Wi-Fi nhà (**chỉ 2,4 GHz**), bấm **Lưu và kết nối**.
5. **WI-FI → TRẠNG THÁI** hiện địa chỉ của bếp trong mạng nhà (ví dụ `192.168` /
   `.31.236`). Mở địa chỉ đó bằng trình duyệt trong cùng mạng.

Xóa Wi-Fi và cài đặt bằng **MENU → KHÔI PHỤC** (giữ nút giữa).

### 7. Home Assistant (MQTT)

1. Trong Home Assistant, cài add-on **Mosquitto broker** và tích hợp **MQTT**, tạo
   một tài khoản cho bếp.
2. Trên trang web của bếp, mục **Home Assistant (MQTT)**, nhập địa chỉ broker (ví
   dụ `mqtt://192.168.31.10:1883`), tài khoản, mật khẩu rồi bấm **Lưu MQTT**.
3. Bếp tự hiện trong tích hợp MQTT với tên **Bếp từ ZCL01M**.

| Thực thể | Nội dung |
|---|---|
| Trạng thái, Chế độ, Lỗi | trạng thái nấu, chế độ, lỗi |
| Nhiệt độ đáy nồi, Nhiệt độ IGBT, Điện áp | cảm biến |
| Mức lửa đặt / thực, Nhiệt độ đặt, Hẹn giờ còn lại | cảm biến |
| Đang nấu, Có nồi | cảm biến nhị phân |
| Dừng nấu | nút bấm |

Topic: `zcl01m/state` (JSON), `zcl01m/status` (`online`/`offline`),
`zcl01m/command` (chỉ nhận `STOP`). Không thể bật bếp từ xa.

### 8. Cập nhật qua Wi-Fi (OTA)

1. Build firmware mới (`.\idf.ps1 build`).
2. Trên trang web, mục **Cập nhật firmware**, chọn file
   `firmware\production\build\zcl01m_firmware.bin` rồi bấm **Cập nhật**.
3. Bếp kiểm tra file, chuyển vùng khởi động và tự khởi động lại sau khoảng 10 giây.

Quy tắc: không cho cập nhật khi đang nấu, chỉ nhận file có tên dự án
`zcl01m_firmware`. File được ghi vào vùng đang không chạy. **Lần cập nhật OTA đầu
tiên sẽ ghi đè firmware gốc Xiaomi trong `ota_0`** (trang web sẽ hỏi xác nhận); sau
đó chỉ khôi phục được firmware gốc bằng bản sao lưu qua dây UART. Nếu bản mới lỗi
khởi động 3 lần liên tiếp, bếp tự quay về vùng trước.

### Ghi chú về bo công suất

| Thanh ghi | Ý nghĩa |
|---|---|
| `R20` | trạng thái; `00` bình thường, `02` không có nồi |
| `R21` | phản hồi tải; trên bo ZCL01M: khoảng 10 khi nghỉ, 25 ở mức 3, 30 ở mức 10, 60 ở mức 56, 78 ở mức 99 |
| `R22` | điện áp lưới − 50 |
| `R23` / `R24` | nhiệt IGBT / nhiệt đáy nồi |
| `R26` | xác nhận đang ra công suất (`01` hạn chế, `02` đầy đủ) |
| `R28` | đời bo: `> 2` dùng bảng tra NTC; `<= 2` gửi thẳng °C |

Bo công suất của ZCL01M báo `R28 = 01`. Trên bo này `R23`/`R24` đã là °C và `R26`
luôn bằng `00`. Vì vậy firmware suy ra xác nhận công suất từ `R21`: chỉ coi là đang
ra công suất khi đang ra lệnh bật **và** `R21 >= 18`. Nếu bo không thật sự ra công
suất, bếp vẫn báo lỗi hết thời gian khởi động (`EST`) và tự dừng.

### Tình trạng

| Hạng mục | Tình trạng |
|---|---|
| Khởi động, OLED, nút bấm, giao diện tiếng Việt | đã thử |
| Đọc điện áp, NTC, IGBT (R28 = 01) | đã thử khi nguội, khi thổi khí nóng và khi đun sôi |
| Chế độ CÔNG SUẤT mức 3–99, Dừng, phát hiện không có nồi | đã thử |
| Chế độ NHIỆT ĐỘ trên bo R28 = 01 | đã thử với nước ở 60 và 70 °C: lên đúng mức, giữ trong khoảng 2 °C; nhiệt rán/chiên (160–190 °C) chưa thử |
| Home Assistant (MQTT) | đã thử: tự nhận thiết bị, số liệu trực tiếp, tự kết nối lại sau cập nhật |
| Cập nhật qua Wi-Fi (OTA) | đã thử: mọi bản từ 1.1.1 tới 1.1.12, luân phiên `ota_0` / `ota_1` |
| Cắm điện lại từ trạng thái tắt hẳn | đã thử: hết lỗi E09 từ bản 1.1.2 |
| Phím cảm ứng TIMER / MENU (I²C, mã `0x12` / `0x13`) | đã thử: TIMER mở hẹn giờ, MENU mở menu / về màn CÔNG SUẤT |
| Tạm dừng / nấu tiếp, nhấc nồi rồi đặt lại, về mức 0 rồi tăng lại, hết giờ hẹn, giữ hủy | đã thử (1.1.8–1.1.12): tạm dừng và mức 0 ngắt hẳn bo công suất (im lặng) |
| Nấu lâu ở mức 99 | đã thử 5,5 phút sau 15 phút dùng liên tục: IGBT chững ở 57–58 °C (ngưỡng cắt 98 °C) |

### Giấy phép

MIT – xem [LICENSE](LICENSE).

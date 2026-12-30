# ZCL01M Firmware

[Tiếng Việt](README.md) · **English** · [Build Manifest](firmware/production/BUILD_MANIFEST.md)

Custom firmware for the **Xiaomi Mijia ZCL01M induction cooker** (`chunmi.ihcooker.yuenan-`, Vietnamese market model with no Wi-Fi in stock firmware) — Vietnamese UI (**TIẾNG VIỆT**), Wi-Fi web panel, Home Assistant (MQTT), and Wi-Fi OTA updates.

> [!CAUTION]
> **Not affiliated with Xiaomi or Chunmi.** This firmware runs on mains-powered cooking equipment — use at your own risk.
> **Never connect a computer or USB-UART adapter to the interface board while the cooker is plugged into mains** (low-voltage ground may be at mains potential). Flash over UART only with the interface board unplugged from the power board, or through a verified isolated USB link (ADuM3160 class).

## Features

- **Multilingual OLED UI:** English, Russian, Chinese and Vietnamese (**TIẾNG VIỆT** default, full diacritics), screen-on while cooking, and large sleep clock.
- **Two cooking modes:** Power (`0–99`) and Temperature (`40–190 °C`, tuned for `R28 = 01` boards).
- **Daily use & safety:** Cooking timer (`TIMER` key), silent Pause & untimed gear-0 with **5-minute** auto-stop, no-pan detection, IGBT/bottom temperature cutoffs, Stop on boot.
- **Local Web UI & Wi-Fi:** Live status, settings, and Wi-Fi OTA updates. **Heating can only be started or adjusted with the cooker's physical controls.**
- **Home Assistant (MQTT):** Auto-discovery under `Bếp từ ZCL01M` (14 entities: state, mode, bottom/IGBT temperatures, mains voltage, target/applied gear, timer, fault, load `R21`, heating/pan binary sensors, and a Stop-only button on `zcl01m/command`).
- **Safe Wi-Fi OTA:** Writes to the inactive slot (`ota_0`/`ota_1`) and automatically falls back to the previous slot after 3 consecutive crash resets.

## Quick Use

- **Cook:** Boots directly to Power gear `0` (blinks while idle). Turn the knob and press the centre button to start.
- **While cooking:** Short press = Pause / Resume (auto-stops after 5 min) · Long press = Stop · Turn knob = Adjust gear (gear `0` without timer also auto-stops after 5 min).
- **Touch keys:** `TIMER` opens timer · `MENU` toggles menu (`T°C`, `WI-FI`, `FACTORY`) · Touch both keys = Cancel.
- **Wi-Fi setup:** `MENU → WI-FI → ON` → join `ZCL01M-SETUP-xxxx` (default password `12345678`, shown under `PASSWORD`) → open `http://192.168.4.1` and enter your **2.4 GHz** Wi-Fi. Once connected, the setup AP turns off automatically (re-opens after 30 s if STA disconnects, or manually for 10 min via `MENU → WI-FI → SETUP`). Check the assigned IP under `WI-FI → STATUS`.
- **Home Assistant (MQTT):** Open the cooker's IP in a browser → **Home Assistant** section → enter `mqtt://<host>:1883`, username and password → **Save MQTT**.
- **Wi-Fi OTA:** Open the cooker's IP → **Cập nhật firmware** → select `firmware/production/build/zcl01m_firmware.bin` → **Cập nhật** (refused while cooking).

## Build & Verification

Requires **ESP-IDF 6.0.2** (default `C:\esp\v6.0.2\esp-idf`) and **Python 3.13**:

```powershell
# Install ESP-IDF 6.0.2 (one-time)
git clone -b v6.0.2 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git C:\esp\v6.0.2\esp-idf
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install --targets esp32
py -3.13 C:\esp\v6.0.2\esp-idf\tools\idf_tools.py install-python-env

# Build & run offline checks (output image must stay < 0x160000 bytes)
.\idf.ps1 build
py firmware\production\tests\policy_tests.py
py firmware\production\tests\safety_check.py
py firmware\production\tests\localization_check.py
```

<details>
<summary><b>Backup stock flash & first UART install / rollback</b></summary>

1. **Back up the full 16 MB stock flash (required, keep private):** enter download mode (hold `IO0` low, pulse `EN` low ~1s, release `IO0`) and verify two identical reads:
   ```powershell
   py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup1.bin
   py -m esptool --port COM8 --baud 460800 --before no-reset read-flash 0 0x1000000 backup2.bin
   Get-FileHash backup1.bin, backup2.bin -Algorithm SHA256
   ```
2. **First install into `ota_1` (`0x170000`)** — leaves stock firmware untouched in `ota_0` (`0x10000`); never use `idf.py flash`:
   ```powershell
   py firmware\lab\ui-test\tools\make_ota_select_entry.py otadata_seq2.bin --sequence 2
   py -m esptool --chip esp32 --port COM8 --baud 230400 --before no-reset --after no-reset write-flash --flash-mode dio --flash-freq 40m --flash-size 16MB 0xE000 otadata_seq2.bin 0x170000 firmware\production\build\zcl01m_firmware.bin
   ```
   *(Note: the **first Wi-Fi OTA update** overwrites `ota_0`; after that, restoring stock requires flashing your `backup1.bin` over UART.)*
3. **Return to stock firmware** (if `ota_0` has not been overwritten by OTA):
   ```powershell
   py -m esptool --chip esp32 --port COM8 --before no-reset erase-region 0xE000 0x1000
   ```

</details>

<details>
<summary><b>Hardware (ESP-WROOM-32D), flashing pins & power-board registers (R28)</b></summary>

| Connector | Signals / ESP32 GPIO |
|---|---|
| Power board (I²C `0x2A`) | SDA 13, SCL 15, 5V, GND |
| Key / LED panel | STB 17, CLK 16, SDN 4 |
| Rotary encoder | S1 34, KA 5, KB 14 |
| Touch I²C (`0x12`/`0x13`) | SDA 19, SCL 18 |
| OLED (SPI) | CS 0, SCLK 25, MOSI 27, RESET 26, D/C 33 |
| Buzzer | GPIO 23 |

- **ESP-WROOM-32D flashing pins** (top view, antenna up, 1.27 mm pitch): `GND` (1/38), `3V3` (2), `EN` (3), `IO0` (25), `RXD0` (34), `TXD0` (35).
- **ZCL01M power board (`R28 = 01`):** `R23`/`R24` (IGBT / bottom temperature) report direct °C (unlike `R28 > 2` lookup-table boards), `R22` = mains voltage − 50, `R20` = status (`00` normal, `02` no pan). Because `R26` stays `00` on these boards, the firmware derives output acknowledgement from load feedback `R21` (`>= 18` while output is commanded).

</details>

## License

MIT — see [LICENSE](LICENSE).

# Codex-O-Meter

[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

**A USB-powered Codex usage monitor for the ESP32 Cheap Yellow Display (CYD).**

Codex-O-Meter displays remaining Codex account usage limits and their reset countdowns on a 2.8-inch ESP32-2432S028R. A Windows computer reads account rate limits through the locally authenticated Codex CLI and sends a compact JSON message over USB serial. No Wi-Fi configuration or API key on the ESP32 is required.

Version: **0.6.1**. This is an independent project, not an official OpenAI product.

![Codex-O-Meter running on the ESP32-2432S028R](docs/images/codex-o-meter.webp)

*Photograph of the actual USB-connected device, showing the two remaining usage windows.*

## Features

- Landscape 320 × 240 interface with large percentages, color-coded thresholds and reset countdowns.
- Animated progress bars, breathing USB status indicator and data-reception pulse.
- Support for primary and secondary rate-limit windows (typically five hours and one week, depending on the account).
- Local demo mode, stale-data indication and USB reconnection.
- No diagnostic screens at startup; optional display gamma correction.

## Architecture

```text
Codex account → Codex CLI app-server → Python monitor → USB serial → ESP32 CYD
```

The monitor calls `account/rateLimits/read`; it does not submit prompts or create model tasks. Authentication remains with the local Codex CLI. Account limit metadata is transmitted to the display at 115200 baud.

## Requirements

- ESP32-2432S028R CYD and a USB data cable.
- Windows PC, Python 3.10+, and Codex CLI authenticated with a ChatGPT account (`codex login`).
- Arduino IDE with ESP32 board support, TFT_eSPI (Bodmer) and ArduinoJson 7.

## 1. Configure and flash the CYD

1. Install TFT_eSPI and ArduinoJson using Arduino IDE Library Manager.
2. Back up the existing TFT_eSPI `User_Setup.h`. Copy `tft-espi/User_Setup.h` into the TFT_eSPI library directory (typically `Documents/Arduino/libraries/TFT_eSPI/`). Make sure `User_Setup_Select.h` selects this setup, rather than an alternative one.
3. Open `CodexMeter/CodexMeter.ino` and select **ESP32 Dev Module**, the appropriate COM port and upload speed 115200.
4. Upload. If automatic bootloader entry fails, hold BOOT, tap RESET, then release BOOT once connection begins. Close the monitor before uploading.

The supplied configuration uses `ILI9341_2_DRIVER`, HSPI, GPIO 13 (MOSI), 12 (MISO), 14 (SCLK), 15 (CS), 2 (DC), and 21 (backlight). It is intended for the CYD variant used during development; other LCD variants can require different settings. The firmware retains the working landscape geometry and includes the optional `LCD_GAMMA_FIX` setting.

Keep exactly one `.ino` firmware in the sketch directory. The Arduino IDE compiles all `.ino` files in that directory together.

## 2. Run the Windows monitor

From PowerShell in the repository root:

```powershell
python -m pip install -r requirements.txt
codex --version
codex login
python monitor.py --once
python monitor.py --list
```

If Windows does not recognize `python`, install Python and ensure it is on PATH (or use `py` if available). Use your actual COM port instead of COM3 below.

```powershell
# Test USB communication with simulated values
python monitor.py --port COM3 --demo
# Stop with Ctrl+C, then display actual account limits
python monitor.py --port COM3
# Optional interval override (seconds)
python monitor.py --port COM3 --interval 60
```

`iniciar.bat COM3` is a convenience launcher. Close Arduino Serial Monitor before starting it. To start automatically with Windows, create a Task Scheduler task triggered at logon under your own Windows account, using the absolute path to `iniciar.bat` and your COM port as the argument.

If the Codex npm shim cannot be detected, provide the path to the native executable with `--codex`.

## USB protocol

One UTF-8/ASCII JSON object per line (newline terminated). Example with **simulated** data:

```json
{"v":1,"status":"demo","primary":{"remaining":78,"minutes":300,"reset":9780},"secondary":{"remaining":34,"minutes":10080,"reset":310860},"interval":60}
```

`remaining` is the percentage available; `minutes` is the window length and `reset` is seconds until renewal. Either window can be null. `status` may be `ok`, `demo` or `error`.

## Privacy and limitations

- No credentials are stored in the firmware or sent over serial. Do not commit the Codex authentication file or personal logs.
- The computer must remain awake, connected to the internet and logged in to Codex for live updates.
- Rate-limit windows and availability depend on the account and CLI version. The polling request is an account metadata operation rather than a model inference; service-side request limits may still apply.
- The TFT_eSPI version before the later UI changes was reported working on the development device. The current gamma correction and full firmware have not been independently compiled or tested on hardware in this packaging environment.

## Tests

```powershell
python -m unittest discover -s tests -v
python monitor.py --once --demo
```

These tests check local normalization and the demo message; they do not contact OpenAI or verify the display.

## Project files

- `monitor.py`: Codex App Server client and serial bridge.
- `CodexMeter/CodexMeter.ino`: ESP32 firmware.
- `tft-espi/User_Setup.h`: display library configuration.
- `requirements.txt`, `iniciar.bat`: host dependencies and launcher.

## References

- [Codex](https://github.com/openai/codex)
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI)
- [ArduinoJson](https://arduinojson.org/)

## License

Distributed under the [MIT License](LICENSE). Copyright (c) 2026 Bruno B. Vizzotto. Third-party dependencies retain their own licenses.

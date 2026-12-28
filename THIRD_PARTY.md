# Third-party code and fonts

These parts are **not** under the [Token Balance license](LICENSE). Each one keeps its own.

| What | License | Where |
|---|---|---|
| GFX Library for Arduino | BSD | `firmware/libraries/GFX_Library_for_Arduino/license.txt` |
| SensorLib | MIT | `firmware/libraries/SensorLib/LICENSE` |
| Bosch Sensortec code inside SensorLib | BSD 3-Clause | Header of each file in `firmware/libraries/SensorLib/src/bosch` |
| XPowersLib | MIT | `firmware/libraries/XPowersLib/LICENSE` |
| ESP32_IO_Expander, esp-lib-utils | Apache 2.0 | `license.txt` in each folder |
| ES8311 driver (Espressif) | Apache 2.0 | `firmware/puck_fw/es8311*`. Text: `firmware/libraries/ESP32_IO_Expander/license.txt` |
| DejaVu fonts | DejaVu / Bitstream Vera | `firmware/tools/fonts/LICENSE-DejaVu.txt`. The letters in `firmware/puck_fw/fonts.h` and in `firmware/bin` are made from them |
| [Arduino core for ESP32 3.3.10](https://github.com/espressif/arduino-esp32/tree/3.3.10) (Espressif) | LGPL 2.1 | Compiled into the files in `firmware/bin`. Text: `firmware/LICENSE-LGPL-2.1.txt` |
| [ESP-IDF 5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4) (Espressif) | Apache 2.0, with parts under other licenses | Compiled into the files in `firmware/bin` |
| `pin_config.h` | From Waveshare's example code for this board, no license stated | `firmware/libraries/Mylibrary` |

The libraries come from Waveshare's package for this board. To keep the download small, examples, tests, large Chinese/Japanese/Korean fonts and Bosch BHI260 firmware files were removed. This project does not use them.

To rebuild the firmware with a changed library, follow "Build it yourself" in the [README](README.md): the project's source code is in this repository, and the LGPL source code is in the Arduino core linked above. The core also uses libraries that Espressif ships already compiled.

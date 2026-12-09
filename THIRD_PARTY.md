# Third-party material

`firmware/RailwayWatch/DEV_Config.h`, `DEV_Config.cpp`, `EPD_1in69e.h` and `EPD_1in69e.cpp` originate from Waveshare's ESP32-S3-ePaper-1.69-ER2 Arduino `04_ePaper_Test` example at commit `d4b22e44d9eabe4c4291299a399ba8fdb9410d6b`.

Source: https://github.com/waveshareteam/ESP32-S3-ePaper-1.69-ER2

The repository's Apache 2.0 license is preserved in `LICENSE-Waveshare`.
Changes made for this project: serialize PMIC I2C access with the RTC; add a 45-second BUSY timeout, latched driver health query and command suppression after failure; reset health at initialization; yield periodically during framebuffer transfer.

`font12.cpp` and `fonts.h` come from that same example and retain their STMicroelectronics copyright, redistribution conditions and disclaimer in full. Include those notices when redistributing binaries using the font. No third-party bitmap artwork is used.

The native ESP-IDF port in `firmware/esp-idf/main/EPD_1in69e.c` retains this same Waveshare driver sequence, adapted to native C/GPIO/delay calls. `components/watch_core/font12.c` and `include/fonts.h` retain the same STMicroelectronics font bytes and notices, with trailing whitespace normalized. Native board transport and application code replace the Arduino wrappers. `watch_draw.c` embeds the project's own 5x7 dial glyphs.

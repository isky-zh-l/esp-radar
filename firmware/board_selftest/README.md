# Board self-test

A screen-less smoke test for a fresh board. It prints chip, flash and PSRAM details over
USB serial, verifies a 256 KiB PSRAM block in two passes, scans nearby Wi-Fi networks,
and blinks the on-board LED once per second.

```bash
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3:PSRAM=opi firmware/board_selftest
arduino-cli upload  --fqbn esp32:esp32:XIAO_ESP32S3:PSRAM=opi -p COM7 firmware/board_selftest
arduino-cli monitor -p COM7 -c baudrate=115200
```

With the `tools/` wrappers: `.\tools\build.bat -Target selftest` and
`.\tools\upload.bat -Target selftest -Port COM7`.

The sketch reports a heartbeat every ten seconds; send `r` to re-run the tests. Use it
before the radar firmware to confirm the board, its 8 MB PSRAM and the USB serial link
are healthy.

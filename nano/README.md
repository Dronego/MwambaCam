# MwambaCam Nano

Firmware for the Seeed Studio XIAO ESP32S3 Sense and its camera and microSD expansion board. The firmware was tested on a board with a 32 GB microSD card.

## Install

From this directory, copy the example Wi-Fi configuration and edit `src/wifi_local.h` to set your password (8–63 characters). Connect the board by USB and upload:

```sh
cp src/wifi_local.example.h src/wifi_local.h
pio run -t upload
```

If several serial devices are connected, add `--upload-port <port>`. Insert a FAT32 microSD card before powering up the board.

## Use

Join the `XIAO-CAMERA` Wi-Fi network with your configured password and open [the camera interface](http://192.168.4.1).

- Toggle the MJPEG live view. Horizontal orientation is corrected at the sensor. Images are 800 × 600 with PSRAM or 640 × 480 without it.
- Take a single JPEG or start a series with an interval in seconds and a duration in minutes. Continuous mode runs until stopped, storage fails or power is lost. A series runs independently of the browser and does not resume automatically after reboot.
- Preview photos stored in `/XIAOCAM` on the microSD.
- Clear the camera's photos or format the entire card as FAT32. Formatting deletes all card contents. Both actions require confirmation in the interface.

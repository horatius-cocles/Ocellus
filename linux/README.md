# Linux for the Compute Module 5

| | Raspberry Pi OS | Ocellus image |
|---|---|---|
| Ready today | yes | no, you build it. The complete build has not been run yet |
| Ports, network, HDMI | yes | expected |
| Menus and console on the internal display | yes | yes |
| Picture of Linux on the internal display, keys, Actions, System | no | yes |

The image is [Flipper OS](https://github.com/flipperdevices/flipperone-linux-build-scripts) (Debian 13) with the kernel of Raspberry Pi, the drivers of the Flipper One and the services of this folder.

| Folder | Content |
|---|---|
| `dts/` | device tree overlay: Pico, microSD, expansion port |
| `boot/config.txt` | firmware settings of the Compute Module |
| `kernel/`, `u-boot/` | patches and options |
| `services/` | `ocellusd` (shutdown, state, actions), `ocellus` (command), the actions |
| `scripts/` | installation, `ocellus-doctor`, `ocellus-profile` |
| `image/` | construction of the image |
| `test/` | `python3 linux/test/test_ocellusd.py`: the service against a fake Pico |

## Build the image

Debian 13 machine (arm64 or amd64), 40 GB free, 1 to 3 hours. The tools it needs are listed at the top of the script.

```
cd linux/image
bash build-ocellus.sh                 result: work/flipper-build/out/ocellus-flipperos-*.img.zst
bash build-ocellus.sh kernel images   only some steps
```

The versions of every source are fixed in the script.

## Write it to the Compute Module

1. Put charged cells in and switch SW101 on. A PC port alone cannot power the board.
2. Linux off, choose *Menu, Flash* on the device, or type `flash` on the command port.
3. Connect the USB-C port to the PC and run [`rpiboot`](https://github.com/raspberrypi/usbboot): `rpiboot -d mass-storage-gadget64`. The internal memory appears as a drive.
4. Write the image with Raspberry Pi Imager. **This erases the Compute Module.** Then shut down and start again.
5. Once, in Linux: run `sudo rpi-eeprom-config -e`, set `POWER_OFF_ON_HALT=1` and add `PSU_MAX_CURRENT=5000`. The first is how the Pico knows that Linux has stopped.
6. Run `sudo ocellus-doctor`.

If you had set the console speed for Raspberry Pi OS, set it back: `baud 1500000`, then `save`.

The commands and the way to add actions are in the [user guide](../docs/user-guide.md#from-linux).

## Change the overlay

The source uses three headers of the kernel, which `build-ocellus.sh sources kernel` prepares in `linux/image/work/linux`:

```
cpp -nostdinc -undef -x assembler-with-cpp -I linux/image/work/linux/include linux/dts/ocellus-overlay.dts | dtc -@ -I dts -O dtb -o linux/dts/ocellus.dtbo
```

# User guide

For the full firmware (`ocellus.uf2`). The parts marked **image** need the Ocellus image of Linux or its services, see [`linux/`](../linux/README.md).

## Power button

| Press | Effect |
|---|---|
| Short, device off | starts Linux |
| Short, Linux on the screen | opens the menu |
| Short, in a menu | back to the main screen |
| Short, screen locked | unlocks |
| Held for 10 s | cuts the power at once |

*Shut down* in the menu asks Linux to stop and cuts the power when it has finished. After 90 s without an answer, the screen offers to cut. With low batteries (6.2 V), the shutdown starts by itself.

The slide switch on the side cuts everything, USB included. Use it for storage, and only once Linux is off.

## Screen and keys

A touch does what you expect. The D-pad moves the highlight, OK chooses, BACK goes back; left and right change a setting. The first press on a sleeping screen only wakes it.

When the picture of Linux is on the screen (**image**), touch and keys go to Linux. The corner at the top left opens the menu, like the power button.

| Key | In Linux | In the console |
|---|---|---|
| D-pad, OK, BACK | arrows, Enter, Backspace | arrows, Enter; BACK leaves |
| ESC, APPS | Z, Tab | Escape, Tab |
| VIEW, EDIT, RUN, SOFT PWR, PTT | X, V, B, C, A | VIEW shows the keyboard, EDIT sends Ctrl+C |

These letters are the ones the Flipper OS interface expects.

## Menus

![Screens](images/screens.png)

| Screen | What it does |
|---|---|
| Linux | picture of Linux (**image**) |
| Actions | on/off actions and commands run by Linux (**image**) |
| Console | text console of Linux, with a touch keyboard. Works without a network and from the first boot messages |
| System | name, address, Wi-Fi, load, temperature, memory, speed limits (**image**) |
| Power | graph of the last 15 minutes, energy used and charged, time left |
| Expansion | switches the 5 V and 3.3 V of the expansion port. An overcurrent cuts it and shows "!" |
| Tools | torch, stopwatch, timer, snake, self test, list of the chips on the internal bus, event log, about |
| Settings | display (brightness, sleep, colours, size of the Linux picture, upside down), power and start, lights and vibration, stealth, factory settings |
| Lock | ignores touch and keys. Hold a finger for 2 s, or press the power button |
| Restart | restarts Linux (**image**) |
| Flash | Linux off: makes the Compute Module wait for an image over USB-C |

Settings are kept once Linux is off. Two of them deserve a word:

- **Charge limit**: 80 or 90 % makes the cells last longer. Choose 100 % before a long day.
- **Stealth**: dim screen, LEDs off, no vibration.

## LEDs

Four LEDs belong to Linux. The fifth shows the power: green, Linux on; orange, starting or stopping; blue, flashing; dim orange, charging; red, low batteries or overcurrent on the expansion port. While the device is off and charging, the five LEDs can show the charge level.

## From Linux

```
ocellus status               batteries, charger, expansion port
ocellus notify "Done"        message on the screen; -w for a warning
ocellus ext on               expansion port on; off
ocellus limit 80             charge limit: 80, 90 or 100
sudo ocellus-doctor          checks the whole chain and says what to look at
sudo ocellus-profile list    system profiles of Flipper OS; create, delete
```

### Your own actions

Every executable file of `/etc/ocellus/actions.d` that belongs to root appears in *Actions*, 12 at most:

```sh
#!/bin/sh
# Name: Local AI
# Confirm: yes
case "$1" in
    state) systemctl is-active --quiet my-ai && echo on || echo off ;;
    run)   systemctl is-active --quiet my-ai && systemctl stop my-ai || systemctl start my-ai ;;
esac
```

`Name` holds up to 23 bytes, `state` prints up to 7 characters or nothing, `Confirm: yes` makes the screen ask first. Actions run as root. Those provided: Wi-Fi, Bluetooth, hotspot, SSH, power saver, restart of the interface. The hotspot shows its password as a message, which the event log keeps.

## From a PC

The micro-USB socket of the Pico, behind the door, gives two serial ports: the Linux console, then the commands of the Pico (`help`). With Python and `pyserial`:

```
python3 firmware/tools/ocellusctl.py status
python3 firmware/tools/ocellusctl.py shot screen.png     screenshot
python3 firmware/tools/ocellusctl.py settime             sets the clock
python3 firmware/tools/ocellusctl.py watch               battery and power, live
```

## Expansion port (J10)

2 × 10 pins, 2.54 mm, on the side of the device. The two supplies are off until you switch the port on, and are limited in current. Signals are **3.3 V only**.

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | 3.3 V, switched | 2 | GND |
| 3 | 5 V, switched | 4 | 5 V, switched |
| 5 | SPI0 MOSI (GPIO10) | 6 | SPI0 MISO (GPIO9) |
| 7 | SPI0 SCK (GPIO11) | 8 | SPI chip select (GPIO5) |
| 9 | GPIO6, radio GDO0 | 10 | GPIO13, radio GDO2 |
| 11 | GPIO12, UART TX to the module | 12 | GPIO17, UART RX from the module |
| 13 | GPIO19, UART TX to the module | 14 | GPIO21, UART RX from the module |
| 15 | GPIO0 | 16 | GPIO1 |
| 17 | GPIO16 | 18 | GPIO20 |
| 19 | input or output of the front panel expander | 20 | GND |

Pins 11 and 12 are prepared for a PN532 NFC reader, 5 to 10 for a CC1101 radio, 13 and 14 for a LoRa or GNSS module (`dtoverlay=ocellus,pio_uart_lora`). The two UARTs cannot run at the same time. Respect the radio rules of your country.

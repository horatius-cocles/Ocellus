# Ocellus

A pocket Linux computer you can build: Raspberry Pi Compute Module 5, Pico 2, two 21700 cells, a 3.5 inch touch display and 14 keys, in a printed enclosure of 98 × 184 × 33 mm.

![Ocellus, front and back](docs/images/device.jpg)

| | |
|---|---|
| Computer | Compute Module 5 with eMMC |
| Network | 2 × gigabit Ethernet, Wi-Fi, Bluetooth, M.2 slot for a USB Wi-Fi card |
| Ports | USB-C, USB 3, HDMI, microSD, 20-pin expansion port, Qwiic |
| Extension | M.2 2242 slot on PCIe, for an AI module or an SSD |
| Power | USB-C Power Delivery at 9 V, two 21700 cells |
| Pico 2 | power, display, keys, Linux console, battery graphs, tools |
| Linux | Raspberry Pi OS, or an image based on Flipper OS |

## Inside

<img src="docs/images/exploded.jpg" alt="Exploded view" width="620">

## Boards

![Main board on both sides, battery board, front panel](docs/images/boards.jpg)

## Build it

1. [Build guide](docs/build-guide.md): order, test, print, assemble
2. [User guide](docs/user-guide.md): screens, keys, commands
3. [Linux image](linux/README.md)

| Folder | Content |
|---|---|
| `hardware/` | KiCad projects, schematics, JLCPCB files |
| `enclosure/` | STL files and OpenSCAD model |
| `firmware/` | Pico 2 firmware, ready to flash, and its source |
| `linux/` | overlay, services, image build |

## Licence

Code and documentation: [MIT](LICENSE). Boards and enclosure: [CERN-OHL-P v2](hardware/LICENSE.txt). Kernel and U-Boot patches: [GPL-2.0](linux/kernel/LICENSE.txt). Others: [THIRD_PARTY.md](THIRD_PARTY.md).

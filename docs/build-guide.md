# Build guide

No unit has been built yet: follow the order of this guide and stop at the first wrong measurement. Lithium cells can burn: use undamaged ones, and stay with the device during its first full charge.

You need a multimeter, small screwdrivers, a PC with a micro-USB **data** cable, and a 3D printer or a printing service. There is nothing to solder.

1. [Order the boards](#1-order-the-boards)
2. [Buy the other parts](#2-buy-the-other-parts)
3. [First test: the main board alone](#3-first-test-the-main-board-alone)
4. [First Linux: Raspberry Pi OS](#4-first-linux-raspberry-pi-os)
5. [Second test: battery board, then cells](#5-second-test-battery-board-then-cells)
6. [Print the enclosure](#6-print-the-enclosure)
7. [Assemble](#7-assemble)
8. [Install the full firmware](#8-install-the-full-firmware)
9. [Troubleshooting](#9-troubleshooting)
10. [Limits](#10-limits)
11. [Change the design](#11-change-the-design)

**Order in two rounds**: the main board first, the battery board and front panel once chapter 4 has passed. The extra shipping is small compared with three faulty boards.

## 1. Order the boards

The files are made for JLCPCB, which also places and solders every part. For each board, use the three files of `hardware/<board>/production/`: the `_gerbers.zip`, the `_bom_jlcpcb.csv` and the `_cpl_jlcpcb.csv` (placement).

| Setting | Main board | Battery board | Front panel |
|---|---|---|---|
| Size | 93.2 × 110.5 mm | 93.2 × 67 mm | 93.2 × 46 mm |
| Layers, thickness | 6, 1.6 mm | 6, 1.6 mm | 4, 1.6 mm |
| Surface finish | ENIG | ENIG | ENIG or lead-free HASL |
| Outer copper | 1 oz | 1 oz | 1 oz |
| Inner copper | **0.5 oz** | **1 oz** | 0.5 oz |
| Impedance control | Yes, stack-up **JLC06161H-3313** | No | No |
| Via covering | **Epoxy filled and capped** | **Epoxy filled and capped** | Tented |
| Assembly | Standard, **both sides** | Standard, **top side** | Standard, **both sides** |
| Confirm parts placement | Yes | Yes | Yes |
| Edge rails | Added by JLCPCB | Added by JLCPCB | Added by JLCPCB |

Order remark, main board: *Edge rails on the left and right sides, please. Connectors stand up to 3 mm over the top edge.*
Order remark, the two others: *Edge rails on the two long sides, please.*

For each board:

1. Open <https://cart.jlcpcb.com/quote>, add the gerber file and apply the settings.
2. Switch "PCB Assembly" on (2 boards assembled out of 5 is the usual minimum), then add the BOM and the CPL.
3. On the parts page, every line must show a part and enough stock. Do not skip a line without a part: find an equivalent first. The `bom.csv` of the board tells what each part does. The scarcest ones in December 2026 were Q105 and Q106 (AO4402) and the cell clips of the battery board, the HDMI socket, SW101 and R201 of the main board.
4. On the placement page, compare the pin 1 dot of each chip with the white mark on the board, and check that every connector opens towards the outside. The angles were computed from the drawings of JLCPCB's library, but the preview has not been checked yet. Look first at:
   - main board: Q1, U3, U205, the eight-pin transistors, the diodes;
   - battery board: U101 to U104 and the transistors. The dot on the red LED D101 marks the other pole than the printed band; its angle is right;
   - front panel: the LEDs, U2, U4, Q5, D2, J13, J14, J15.

   `CM1A` and `CM1B` are the two connectors of the Compute Module, `U1A` and `U1B` the two sockets of the Pico.
5. Accept the hand-soldering fee: it covers the through-hole parts.
6. After payment JLCPCB e-mails the final placement. Answer in time.

As an order of magnitude (estimate of December 2026, delivered in Europe with taxes, 2 assembled sets): 460 € for the main board alone, 800 € for the three boards.

When a board arrives, photograph both sides, then snap the rails off by hand.

## 2. Buy the other parts

**For the first test**

- Raspberry Pi Compute Module 5 with eMMC. The design is based on the 4 GB, 16 GB eMMC, Wi-Fi version.
- Raspberry Pi Pico 2 **H** (with its pin headers)
- USB-C Power Delivery charger of 30 W or more that **lists a 9 V output**, with a USB-C to USB-C cable
- Fan 30 × 30 × 7 mm, 5 V, 4-pin JST SH plug wired as on the Raspberry Pi 5
- USB stick, network cable, HDMI display, USB keyboard and mouse with a small hub (the board has one USB socket)

**For the complete device**

| Part | Reference | Qty |
|---|---|---|
| Cells | 21700, flat top, **70 mm long** (no built-in protection board, which makes them longer), same model and age, 8 A or more | 2 |
| Display | Waveshare 29318, 3.5 inch capacitive touch (ST7796S, FT6336U) | 1 |
| Display cable, 15 wires, about 100 mm | JST AGHGH28K102 leads and GHR-15V-S housings | 15 + 2 |
| Front panel cable, 12 wires, 100 mm | JST **A12SR12SR30K102A** | 1 |
| Power cable, 5 wires, about 100 mm | JST ASXHSXH22K102 leads and XHP-5 housings | 5 + 2 |
| Charger data cable, 4 wires, 100 mm | Adafruit 4210 (Qwiic / STEMMA QT) | 1 |
| Vibration motor and its cable | Seeed Grove 105020003, Adafruit 4528 | 1 + 1 |
| CM5 antenna, **U.FL** plug | TE 2108857-4 | 1 |
| Screws M2.5 × 10, thread-forming | lid, from the back | 4 |
| Screws M2.5 × 6, thread-forming, head 2 mm high at most | main board (5), front panel (4) | 9 |
| Self-adhesive foam pads, 3 mm thick | behind the display | 4 |
| Thin double-sided tape | display, antennas, motor | |

**Options**

| Part | Reference | Qty |
|---|---|---|
| Wi-Fi card | ALFA AWM27921BU, M.2 2230 key B, USB | 1 |
| Its antennas, **MHF4** plug, at most 47 × 9 mm | Linx ANT-W63-FPC-LH100M4 | 2 |
| AI module | Hailo HM218B1C2HAE, M.2 **2242** key M | 1 |
| Screws M2 × 3 | one per M.2 card | 2 |

**Compare the pin order printed on the back of your display with the net names of J2** in the [schematic](../hardware/main/ocellus_main_schematic.pdf) before you power it.

The two cables with separate leads are put together by hand: push each crimped lead into its housing until it clicks, position 1 to position 1, 2 to 2, and so on. Display leads of 203 mm (AGHGH28K203) also work, folded flat under the display; 51 mm is too short.

Check the 12-wire cable with the multimeter before you plug it in: pin 1 must reach pin 1. The kind whose name ends in **B** puts 5 V on the wrong pins.

## 3. First test: the main board alone

No display, no front panel, no battery board, no cells. A PC cannot power the board: it gives 5 V, the board needs 9 V.

![What to plug into the main board, and where](images/connections.png)

### Load the test program

1. Take the Pico alone. Hold its BOOTSEL button while you plug it into the PC. A drive named RP2350 appears.
2. Copy `firmware/release/ocellus_test.uf2` onto it. The Pico restarts by itself.
3. Unplug it and push it into its two sockets, USB socket towards the ports of the board.

### Measure before fitting the Compute Module

1. Look at the two J105 pads, marked "TEST: FORCE 5V". They must **not** be bridged. Leave them open for the whole build.
2. Plug the 9 V charger into the USB-C socket of the board, and the Pico into the PC.
3. Find the ON position of the slide switch SW101, near the USB-C corner. It cuts the 5 V of the whole board, **even on USB power**. Measure TP4 with the black lead on TP1: if it reads 0 V, slide SW101 the other way. Mark the ON side and leave it there.
4. Measure, with the black lead on TP1. The test points are on the front side of the board, near the DISPLAY socket.

| Point | Expected | Meaning |
|---|---|---|
| TP2, TP3 | about 9 V | input and system supply |
| TP4 | 5 V | 5 V converter |
| TP7 | 3.3 V | 3.3 V converter |
| TP5 | 0 V | supply of the Compute Module, still off |

If one value is wrong, unplug everything and stop. Do not fit the Compute Module.

LED of the Pico: 1 flash, no 5 V on the board; 2 flashes, ready; 3 flashes, refusal or fault; steady, Compute Module on; fast blinking, starting or shutting down.

### Fit the Compute Module and switch it on

1. Unplug both cables. Lay the Compute Module on its two connectors and press evenly until it clicks. Plug the fan into J303 and hold it so that it blows on the module.
2. Plug both cables in. The PC now has two new serial ports: the first is the Linux console, the second takes commands. Open the second one with a terminal program such as PuTTY or `screen`.
3. Type `status`, then `on`. TP5 rises to 5 V, then TP8 to 3.3 V.

`help` lists the commands. `off` asks Linux to shut down, then cuts the 5 V. `forceoff` cuts at once: unsaved files are lost.

Without the battery board, `status` shows no battery and no charger. That is normal.

## 4. First Linux: Raspberry Pi OS

Start with the standard Raspberry Pi OS: it tests Ethernet, USB, HDMI and Wi-Fi without any special image.

1. With Raspberry Pi Imager, write Raspberry Pi OS (64-bit, with desktop) to the USB stick. In its settings, choose a user, a password, and turn SSH on.
2. Open `config.txt` on the stick and add at the end:

   ```
   [all]
   usb_max_current_enable=1
   dtparam=ant2
   dtoverlay=gpio-shutdown,gpio_pin=4,active_low=1,gpio_pull=up
   dtparam=uart0_console
   ```

   The first line lets the module start from USB on this board. The second selects the external antenna: connect one to the U.FL socket of the module, or Wi-Fi will be very weak. The third makes `off` work. The last sends the Linux console to the Pico.
3. Plug in the hub with the stick, the keyboard and the mouse, the HDMI display, and the network cable into Ethernet 1. Type `on`.
4. Once the desktop is there, open *Accessories, SD Card Copier* and copy the USB stick to the internal memory (`mmcblk0`). **This erases the internal memory.**
5. Tell the module to drop its 3.3 V when it stops: this is how the Pico knows that it can cut the 5 V. Run `sudo rpi-eeprom-config -e`, set `POWER_OFF_ON_HALT=1` and add `PSU_MAX_CURRENT=5000`, save, then `sudo reboot`.
6. Type `sudo poweroff`. When the LED of the Pico is no longer steady, unplug the stick and type `on`.

Check before you order the other boards:

- [ ] both Ethernet ports get an address (`ip a`)
- [ ] the USB socket reads a USB 3 stick, HDMI shows a picture, Wi-Fi sees networks
- [ ] `off`, then `on`, five times without a fault
- [ ] after 30 minutes of use, no part is too hot to touch
- [ ] `vcgencmd get_throttled` answers `0x0`

## 5. Second test: battery board, then cells

On the bench, outside the enclosure, with everything unplugged at the start.

Use two cells of the same model, age and charge, with an intact sleeve and top ring: the clips are bare metal, and a cut sleeve near the plus end shorts the cell before the fuse. Press them straight down, do not slide them. Do the first full charge on a surface that cannot burn, and unplug it if a cell gets hot.

1. Connect the 5-wire cable from J102 of the main board to J101 of the battery board, and the 4-wire cable from J103 of the main board to J102 of the battery board.
2. **Without cells**, SW101 on, plug in the 9 V charger and the Pico. Type `scan`: `0x6b`, the charger, must appear. `status` now shows the USB-C voltage.
3. Unplug everything and slide SW101 off. Check that both cells have nearly the same voltage.
4. Insert both cells as the "+" and "−" on the board show. **They face opposite ways**; do not count on the protection against a reversed cell.
5. Slide SW101 on, then plug in USB. The cells stay cut off until USB has been plugged in once: that is normal.
6. Type `status`: the battery voltage is between 6.4 and 8.4 V, and the current is positive while charging.
7. Unplug the charger. The board must keep running.

Charging is limited to about 9 W by the hardware, so a full charge takes several hours. An unused device loses about 0.3 Ah a month: recharge it every month or two.

## 6. Print the enclosure

Print it once you have the boards and the display in hand, so that you can compare the parts first. The files are in `enclosure/`. About 130 g.

| File | Part | Position on the plate |
|---|---|---|
| `ocellus_back_shell.stl` | back shell | floor on the plate |
| `ocellus_lid.stl` | lid | **turned over**, front face on the plate |
| `ocellus_key_caps.stl` | 14 key caps | flange on the plate |
| `ocellus_pico_door.stl` | door over the Pico | flat side on the plate |

- Material: **PETG**, because the two snap arms of the lid have to bend.
- The parts are placed as in the finished device: use "drop to plate" in the slicer.
- Start with a 0.4 mm nozzle, 0.2 mm layers and 3 walls. Look at the preview for places that need support, the slots of the shell and the snap arms first.
- Print the door and the key caps first. They are quick and show whether your printer needs a size correction: the caps have 0.3 mm of play around them.

## 7. Assemble

![Left: boards, cells, front panel and display in the shell. Right: the lid, seen from inside](images/open.jpg)

The parts of the main board face the floor of the shell, so everything under it goes in first.

| Cable | From | To |
|---|---|---|
| Power, 5 wires | main J102 "BATTERY" | battery board J101 |
| Charger data, 4 wires | main J103 "CHARGER I2C" | battery board J102 |
| Keys, 12 wires | main J13 "FRONT PANEL" | front panel J13, on its back |
| Display, 15 wires | main J2 "DISPLAY" | display |
| Motor, 4 wires | front panel J15 | motor module |

J15 of the front panel looks like a Qwiic socket but carries 5 V: plug only the motor module into it.

### Back shell

![Inside of the shell: fan, antennas in orange, opening for the Pico](images/shell.jpg)

1. Stick the antennas into the recesses of the floor: the two Wi-Fi antennas in the long ones (48 × 10 mm), the CM5 antenna in the shorter one next to the fan (42 × 10 mm). Put the fan between its four brackets.
2. On the main board, fit the Compute Module, the Pico and the M.2 cards, each card with one M2 × 3 screw. Connect the antennas, the fan and the power cable (J102).
3. On the battery board, plug the 4-wire cable into J102.
4. Lower both boards straight down into the shell. Fix the main board with five M2.5 × 6 screws.
5. From above, plug the power cable into J101 of the battery board and the 4-wire cable into J103 of the main board.
6. Slide SW101 off, then insert both cells as marked. The lid covers them, so they go in now.

### Lid

1. Lay the lid face down. Drop the 14 key caps into their openings, from the inside.
2. Fix the front panel with four M2.5 × 6 screws. Press each key: it must click and come back.
3. Clean the glass and tape the display around the window. Its cable socket goes to the right-hand side seen from the front. Do not press on the glass.
4. Tape the motor module in its place beside the front panel and plug its cable into J15.
5. Put the four foam pads on the back of the display.

### Closing

1. Put the lid beside the shell. Connect the 12-wire cable, then the 15-wire cable.
2. Fold the cables flat and close the lid. It must close without force: if it does not, a cable is pinched.
3. Put the four M2.5 × 10 screws in from the back, and stop as soon as they hold.
4. Slide SW101 on through the slot in the side, plug USB in once to wake the cells, then fit the door.

## 8. Install the full firmware

1. Shut Linux down. Open the door in the back, hold BOOTSEL, and connect the Pico to the PC. If the test program or an earlier version is running, the command `bootsel` does the same without the button.
2. Copy `firmware/release/ocellus.uf2` onto the RP2350 drive.
3. The home screen appears. If it is upside down, change *Settings, Display, Upside down*.
4. Run *Menu, Tools, Self test*: colours, touch, buttons, LEDs, vibration. *Tools, About* must show "yes / yes / yes" for the panel, the touch and the charger.
5. With Raspberry Pi OS, set the speed of the Linux console: open the command port, type `baud 115200`, then `save` while the Compute Module is off.

With Raspberry Pi OS the internal display shows the menus and the console, but no picture of Linux: that needs the image of [`linux/`](../linux/README.md).

Next: the [user guide](user-guide.md).

## 9. Troubleshooting

| What you see | Look at |
|---|---|
| No voltage on TP2 | the charger offers no 9 V, or the cable: try another charger |
| 1 flash of the Pico LED | no 5 V on the board: SW101 is off, or the charger gives no 9 V. Measure TP3, then TP4 |
| 3 flashes | type `status` and read the reason |
| "The CM5 3.3 V never came up" | unplug, take the Compute Module out and press it in again |
| "Powered without the Pico: J105 bridged?" | the J105 pads are bridged |
| The Compute Module is on but does not start from USB | `usb_max_current_enable=1` is missing on the stick |
| Dead on cells | slide SW101 on, plug USB in once, check both cells |
| The cells do not charge | one cell only, or cells inserted while USB was plugged: insert both, unplug USB, plug it in again |
| `scan` does not show `0x20` | 12-wire cable of the front panel |
| `scan` does not show `0x6b` | 4-wire cable of the battery board |
| `scan` does not show `0x38` | display cable (touch) |
| Weak Wi-Fi | antenna not connected, or `dtparam=ant2` missing |
| `off` ends with "Linux did not shut down in 90 s" although the screen went black | `POWER_OFF_ON_HALT=1` is missing: `sudo rpi-eeprom-config` shows it |
| Empty Linux console | `dtparam=uart0_console` is missing (Raspberry Pi OS) |
| Unreadable Linux console | wrong speed: `baud 115200` for Raspberry Pi OS, `baud 1500000` for the Ocellus image |

## 10. Limits

- Never built: heat, noise, radio range, battery life and high-speed signals are not measured, and the play of the enclosure is not tuned.
- The charger must offer 9 V. On USB alone, 27 W does not cover a full load and a charge together: the cells then help.
- The cells wake up only when USB is plugged in, after they are inserted or after a deep discharge.
- With SW101 off, the charge limit of the settings is not applied.
- The charge input takes up to 1 A, also from the USB port of a PC.
- NFC and LoRa modules cannot run at the same time.

## 11. Change the design

The checks need KiCad 7 with its Python module, the firmware needs the Pico SDK 2.2.0, CMake and `gcc-arm-none-eabi`.

| Part | After a change |
|---|---|
| Boards | change the schematic, the layout, `netlist.csv` and `bom.csv` together, then `python3 hardware/tools/check_boards.py` and `python3 hardware/tools/check_heights.py` |
| Production files | `python3 hardware/tools/export_fab.py main` (or `battery`, `front_panel`) |
| Main board and firmware pins | `python3 firmware/tools/check_pins.py hardware/main/netlist.csv` |
| Enclosure | change `enclosure/generate.py`, never the `.scad` file, then `python3 enclosure/generate.py` (OpenSCAD, `xvfb-run`) |
| Firmware | `cmake -S firmware -B build && cmake --build build -j4`, then `sh firmware/test/run_tests.sh` |
| Linux services | `python3 linux/test/test_ocellusd.py` |

The Pico answers Linux over I2C at address `0x69`, with the protocol of the Flipper One microcontroller. The registers are described in [`regs.h`](../firmware/src/regs.h).

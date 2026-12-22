#!/usr/bin/env python3
"""Talks to the Pico over USB (second serial port, "Pico commands"). Needs pyserial.

  ocellusctl.py status                 any command of the Pico: status, log, json, on, off, ...
  ocellusctl.py shot screen.png        screenshot
  ocellusctl.py settime                sets the clock of the Pico from this computer
  ocellusctl.py watch                  battery and power, one line every 2 seconds
  ocellusctl.py -p /dev/ttyACM1 ...    when the port is not found by itself
"""
import argparse, calendar, json, struct, sys, time, zlib

PROMPT = b"ocellus> "


def decode(data, width, height):
    """Runs of (count, color low, color high), RGB565, to RGB bytes."""
    out = bytearray()
    for i in range(0, len(data) - 2, 3):
        n, c = data[i], data[i + 1] | data[i + 2] << 8
        out += bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)) * n
    if len(out) != width * height * 3:
        raise ValueError("incomplete picture")
    return bytes(out)


def png(rgb, width, height):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = b"".join(b"\0" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


class Pico:
    def __init__(self, port):
        self.port = port
        self.port.write(b"\r")
        time.sleep(0.2)
        self.port.reset_input_buffer()

    def ask(self, command):
        self.port.write(command.encode("ascii") + b"\r")
        text = self.port.read_until(PROMPT)
        if not text.endswith(PROMPT):
            raise TimeoutError("the Pico does not answer")
        return text[:-len(PROMPT)].decode("ascii", "replace").split("\r\n", 1)[-1].rstrip()

    def shot(self):
        self.port.write(b"shot\r")
        header = self.port.read_until(b" RLE\r\n").split()
        width, height = int(header[-3]), int(header[-2])
        data, pixels = bytearray(), 0
        while pixels < width * height:
            run = self.port.read(3)
            if len(run) < 3:
                raise TimeoutError("incomplete picture")
            data += run
            pixels += run[0]
        self.port.read_until(PROMPT)
        return png(decode(data, width, height), width, height)


def find_port():
    from serial.tools import list_ports
    found = sorted((p for p in list_ports.comports() if "Ocellus" in (p.product or "")), key=lambda p: (p.location or "", p.device))
    named = [p for p in found if "command" in (p.interface or "").lower()]
    if not found:
        sys.exit("No Ocellus found on USB. Use -p with the name of the port.")
    return (named or found[1:] or found)[0].device


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("-p", "--port")
    a.add_argument("command", nargs="+")
    args = a.parse_args()
    import serial
    pico = Pico(serial.Serial(args.port or find_port(), 115200, timeout=5))
    what = args.command[0]
    if what == "shot":
        name = args.command[1] if len(args.command) > 1 else "ocellus.png"
        with open(name, "wb") as f:
            f.write(pico.shot())
        print(name)
    elif what == "settime":
        print(pico.ask(f"time {calendar.timegm(time.localtime())}"))
    elif what == "watch":
        while True:
            s = json.loads(pico.ask("json"))
            print(f"{time.strftime('%H:%M:%S')}  CM5 {s['cm5']:9} {s['percent']:4} %  {s['battery_mv']:5} mV  {s['battery_ma']:+6} mA  USB-C {s['usb_mv']:5} mV {s['usb_ma']:5} mA", flush=True)
            time.sleep(2)
    else:
        print(pico.ask(" ".join(args.command)))


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, BrokenPipeError):
        pass
    except (TimeoutError, ValueError) as e:
        sys.exit(str(e))

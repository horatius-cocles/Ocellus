#!/usr/bin/env python3
"""tools/ocellusctl.py against a fake serial port."""
import os, struct, sys, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import ocellusctl

W, H = 480, 320
picture = [0xF800 if (x // 7 + y // 5) % 3 == 0 else 0x07E0 if x > 300 else 0x001F for y in range(H) for x in range(W)]


def rle(px):
    out, i = bytearray(), 0
    while i < len(px):
        n = 1
        while n < 255 and i + n < len(px) and px[i + n] == px[i]:
            n += 1
        out += bytes((n, px[i] & 255, px[i] >> 8))
        i += n
    return bytes(out)


class Port:
    def __init__(self): self.buf = b""
    def reset_input_buffer(self): self.buf = b""
    def write(self, d):
        c = d.strip().decode()
        self.buf += d.strip() + b"\r\n"
        if c == "shot": self.buf += b"SHOT 480 320 RLE\r\n" + rle(picture) + b"\r\n"
        elif c == "json": self.buf += b'{"cm5":"off"}\r\n'
        self.buf += b"ocellus> "
    def read(self, n): r, self.buf = self.buf[:n], self.buf[n:]; return r
    def read_until(self, end): i = self.buf.index(end) + len(end); return self.read(i)


pico = ocellusctl.Pico(Port())
assert pico.ask("json") == '{"cm5":"off"}'
p = pico.shot()
assert p[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", p[16:24]) == (W, H)
n = struct.unpack(">I", p[33:37])[0]
rows = zlib.decompress(p[41:41 + n])
assert len(rows) == H * (1 + W * 3) and rows[1:4] == b"\xff\0\0" and rows[1 + 3 * 479:4 + 3 * 479] == b"\0\xff\0"
assert pico.ask("json") == '{"cm5":"off"}'
print("test_ocellusctl: OK")

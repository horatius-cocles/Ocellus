#!/usr/bin/env python3
"""ocellusd and ocellus against a simulated Pico, on any Linux PC. No hardware needed."""
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))
services = os.path.join(here, "..", "services")
sys.dont_write_bytecode = True
tmp = tempfile.TemporaryDirectory()
os.environ["OCELLUS_LIB"] = services
os.environ["OCELLUS_ACTIONS"] = tmp.name


def load(name):
    loader = importlib.machinery.SourceFileLoader(name, os.path.join(services, name))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


ocellusd, ocellus = load("ocellusd"), load("ocellus")
mcu = ocellusd.mcu


class FakePico(mcu.Pico):
    """Only the transport is replaced: addresses and byte order go through the real code."""
    def __init__(self):
        self.bus, self.mem, self.writes = 1, bytearray(0x10000), []
        self.set(mcu.MAGIC, mcu.MAGIC_VALUE)

    def _transfer(self, *messages):
        a = int.from_bytes(messages[0][1][:2], "big")
        data = messages[0][1][2:]
        if len(messages) == 2:
            return bytes(self.mem[a:a + 2])
        self.mem[a:a + len(data)] = data
        self.writes.append(a)
        return data

    def set(self, r, v): self.mem[r:r + 2] = v.to_bytes(2, "little")
    def slot(self, n, size=32, offset=0): return bytes(self.mem[0x8100 + n * 32 + offset:][:size]).split(b"\0")[0].decode()
    def close(self): pass


def action(name, body, mode=0o755):
    p = os.path.join(tmp.name, name)
    with open(p, "w") as f:
        f.write("#!/bin/sh\n" + body)
    os.chmod(p, mode)


action("10-lamp", '# Name: Lamp\ncase "$1" in state) [ -e "$0.on" ] && echo on || echo off;; run) touch "$0.on";; esac\n')
action("20-erase", "# Name: Erase the disk now please\n# Confirm: yes\n[ \"$1\" = run ] && exit 3\n")
action("30-open", "# Name: Open to all\n", 0o777)
action("40-text", "# Name: Not executable\n", 0o644)

pico = FakePico()
s = ocellusd.Service(pico)
assert s.step(0)
assert pico.slot(mcu.T_HOSTNAME) and "  " in pico.slot(mcu.T_OS)
assert pico.read(mcu.HOST_BEAT) == 1 and 0 < pico.read(mcu.HOST_MEM) <= 100 and pico.read(mcu.HOST_DISK) <= 100
t = pico.read(mcu.TIME_HI) << 16 | pico.read(mcu.TIME_LO)
assert abs(t - ocellusd.calendar.timegm(time.localtime())) < 3
assert pico.writes.index(mcu.TIME_LO) < pico.writes.index(mcu.TIME_HI)       # the high half sets the clock
assert pico.slot(8, 24) == "Lamp" and pico.slot(8, 8, 24) == "off"
assert pico.slot(9, 24) == "!Erase the disk now pl" + "e" and len(pico.slot(9, 24)) == 23
assert pico.slot(10, 24) == ""                                               # writable by anyone: refused
pico.writes.clear(); s.step(1); assert pico.writes == []                     # nothing sent for nothing
s.step(6); assert pico.read(mcu.HOST_BEAT) == 2 and mcu.HOST_LOAD in pico.writes

# Actions: taken, run, answered
def play(number):
    pico.set(mcu.ACTION, number); pico.set(mcu.ACTION_DONE, 0)
    for i in range(100):
        s.step(7)
        if pico.read(mcu.ACTION_DONE): return pico.read(mcu.ACTION_DONE)
        time.sleep(0.02)
assert play(1) == 1 and pico.read(mcu.ACTION) == 0 and pico.slot(8, 8, 24) == "on"
assert play(2) == 2 | 3 << 8
assert play(3) == 3 | 1 << 8 and play(200) == 200 | 1 << 8

# The Pico restarted: everything again, and "nothing is running"
pico.set(mcu.UPTIME_S, 500); s.step(8); pico.mem[0x8060:0x8400] = bytes(0x3A0); pico.set(mcu.UPTIME_S, 3); s.step(9)
assert pico.slot(8, 24) == "Lamp" and pico.read(mcu.HOST_BEAT) and pico.read(mcu.ACTION_DONE) == 0xFF00

# Shutdown and restart, without doing it
asked = []
real, ocellusd.subprocess.run = subprocess.run, lambda c, **k: asked.append(c) if c[0] == "systemctl" else real(c, **k)
for value, verb in ((1, "poweroff"), (2, "reboot")):
    pico.set(mcu.SHUTDOWN_REQ, value); assert not s.step(10); assert asked.pop() == ["systemctl", verb]
pico.set(mcu.SHUTDOWN_REQ, 0x4001); assert s.step(10) and not asked
ocellusd.subprocess.run = real

# Texts are cut between two characters
assert mcu.cut("é" * 20, 32) == ("é" * 15).encode() + b"\0" and len(mcu.cut("x" * 99, 24)) == 24

# Command line
ocellus.mcu.Pico = lambda: pico
ocellus.time.sleep = lambda n: None
assert ocellus.main(["notify", "-w", "Hello", "world"]) == 0 and pico.slot(4, 64) == "Hello world" and pico.read(mcu.NOTIFY) == 2
assert ocellus.main(["limit", "80"]) == 0 and pico.read(mcu.CHARGE_LIMIT) == 80 and ocellus.main(["limit", "50"]) == 2
assert ocellus.main(["ext", "on"]) == 0 and pico.read(mcu.EXT_PORT) == 1
pico.set(mcu.BATT_FLAGS, 1); pico.set(mcu.BATT_MA, 0xFFFF - 999); assert ocellus.main(["status"]) == 0
assert pico.read(mcu.BATT_MA, signed=True) == -1000

# The actions delivered: syntax, name that fits (both installers make them executable)
folder = os.path.join(services, "actions.d")
for n in sorted(os.listdir(folder)):
    p = os.path.join(folder, n)
    a = ocellusd.Action(p)
    assert len(a.name.encode()) < mcu.ACTION_NAME and a.name != n, n
    subprocess.run(["sh", "-n", p], check=True)
print("test_ocellusd: OK")

"""Ocellus: registers of the Pico, seen from Linux. Python standard library only.

The Pico answers at address 0x69 with the register map of the Flipper One, plus the 0x8000 block
described in firmware/src/regs.h. I2C_RDWR transfers do not disturb the kernel driver bound to the
same address: each one is a complete transaction."""
import ctypes
import fcntl
import glob
import os

ADDRESS = 0x69
MAGIC = 0x8000
MAGIC_VALUE = 0xF122
VERSION = 0x8002
BATT_MV, BATT_MA, BATT_PCT, BATT_FLAGS, VSYS_MV = 0x8010, 0x8012, 0x8014, 0x8016, 0x8018
VBUS_MV, CHARGE_STATE, UPTIME_S = 0x801C, 0x801E, 0x8030
SHUTDOWN_REQ, EXT_PORT = 0x8040, 0x8050
TIME_LO, TIME_HI = 0x8060, 0x8062
HOST_TEMP, HOST_LOAD, HOST_MEM, HOST_DISK, HOST_FLAGS, HOST_BEAT = 0x8070, 0x8072, 0x8074, 0x8076, 0x8078, 0x807A
ACTION, ACTION_DONE, NOTIFY, CHARGE_LIMIT = 0x8080, 0x8082, 0x8084, 0x8086
TEXT, SLOT = 0x8100, 32
T_HOSTNAME, T_IP, T_WIFI, T_OS, T_NOTE, T_ACTION = 0, 1, 2, 3, 4, 8
ACTIONS_MAX, ACTION_NAME = 12, 24

I2C_RDWR = 0x0707
I2C_M_RD = 1


class _Msg(ctypes.Structure):
    _fields_ = [("addr", ctypes.c_uint16), ("flags", ctypes.c_uint16), ("len", ctypes.c_uint16), ("buf", ctypes.POINTER(ctypes.c_uint8))]


class _Data(ctypes.Structure):
    _fields_ = [("msgs", ctypes.POINTER(_Msg)), ("nmsgs", ctypes.c_uint32)]


class NoPico(OSError):
    pass


def cut(text, size):
    """UTF-8, zero-terminated, at most size bytes, never cut in the middle of a character."""
    return text.encode("utf-8")[:size - 1].decode("utf-8", "ignore").encode("utf-8") + b"\0"


class Pico:
    def __init__(self):
        devices = sorted(glob.glob("/sys/bus/i2c/devices/*-0069"))
        if not devices:
            raise NoPico("the Pico is not declared: sudo ocellus-doctor")
        self.bus = int(os.path.basename(devices[0]).split("-")[0])
        self.fd = os.open(f"/dev/i2c-{self.bus}", os.O_RDWR | os.O_CLOEXEC)

    def close(self):
        os.close(self.fd)

    def _transfer(self, *messages):
        buffers = [(ctypes.c_uint8 * len(data)).from_buffer_copy(data) for _, data in messages]
        msgs = (_Msg * len(messages))(*[_Msg(ADDRESS, flags, len(b), b) for (flags, _), b in zip(messages, buffers)])
        fcntl.ioctl(self.fd, I2C_RDWR, _Data(msgs, len(messages)))
        return bytes(buffers[-1])

    def read(self, register, signed=False):
        two = self._transfer((0, register.to_bytes(2, "big")), (I2C_M_RD, b"\0\0"))
        return int.from_bytes(two, "little", signed=signed)

    def write(self, register, value):
        self._transfer((0, register.to_bytes(2, "big") + (value & 0xFFFF).to_bytes(2, "little")))

    def write_bytes(self, register, data):
        self._transfer((0, register.to_bytes(2, "big") + data))

    def text(self, slot, text, size=SLOT, offset=0):
        self.write_bytes(TEXT + slot * SLOT + offset, cut(text, size))

    def check(self):
        if self.read(MAGIC) != MAGIC_VALUE:
            raise NoPico("the Pico does not run the Ocellus firmware")

    def notify(self, message, warning=False):
        self.text(T_NOTE, " ".join(message.split()), 2 * SLOT)
        self.write(NOTIFY, 2 if warning else 1)

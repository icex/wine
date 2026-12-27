"""Virtual gamepads for run.py: uinput for the SDL and evdev buses, uhid for hidraw.

Only gamepads, never a keyboard or a mouse: the machine may have a desktop
session that would listen to those. The device nodes are made by hand, because
the test container has its own /dev, and so that Wine sees no other device.
"""
import fcntl
import glob
import os
import struct
import time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN = dict(a=0x130, b=0x131, x=0x133, y=0x134, tl=0x136, tr=0x137, select=0x13A,
           start=0x13B, guide=0x13C, thumbl=0x13D, thumbr=0x13E)
# name: code, minimum, maximum; the layout of the xpad driver
ABS = dict(lx=(0, -32768, 32767), ly=(1, -32768, 32767), lt=(2, 0, 255),
           rx=(3, -32768, 32767), ry=(4, -32768, 32767), rt=(5, 0, 255),
           hat_x=(16, -1, 1), hat_y=(17, -1, 1))


def make_node(path, dev_file):
    major, minor = map(int, open(dev_file).read().split(":"))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):
        os.unlink(path)
    os.mknod(path, 0o020666, os.makedev(major, minor))
    os.chmod(path, 0o666)
    return path


def wait_for(pattern):
    for _ in range(200):
        found = glob.glob(pattern)
        if found:
            return found[0]
        time.sleep(0.01)
    raise RuntimeError("no " + pattern)


class UinputPad:
    """An Xbox 360 pad, or with vendor 28de:11ff the virtual pad of Steam Input."""

    ABS = ABS
    BTN = BTN

    def __init__(self, vendor, product, name):
        self.fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
        fcntl.ioctl(self.fd, 0x40045564, EV_KEY)
        fcntl.ioctl(self.fd, 0x40045564, EV_ABS)
        for code in self.BTN.values():
            fcntl.ioctl(self.fd, 0x40045565, code)
        for code, low, high in self.ABS.values():
            fcntl.ioctl(self.fd, 0x40045567, code)
            fcntl.ioctl(self.fd, 0x401C5504, struct.pack("<H2x6i", code, 0, low, high, 0, 0, 0))
        fcntl.ioctl(self.fd, 0x405C5503, struct.pack("<4H80sI", 3, vendor, product, 0x110, name.encode(), 0))
        fcntl.ioctl(self.fd, 0x5501)
        sysname = fcntl.ioctl(self.fd, 0x8040552C, bytes(64)).split(b"\0")[0].decode()
        event = wait_for(f"/sys/devices/virtual/input/{sysname}/event*/dev")
        self.node = make_node("/dev/input/" + event.split("/")[-2], event)

    def set(self, **state):
        data = b""
        for name, value in state.items():
            kind, code = (EV_KEY, self.BTN[name]) if name in self.BTN else (EV_ABS, self.ABS[name][0])
            if name in ("lt", "rt"):
                value = int(value * 255)
            elif name == "throttle":
                value = int(value * 65535) - 32768
            elif name in ("gas", "brake", "clutch"):
                value = 255 - int(value * 255)
            elif kind == EV_ABS and not name.startswith("hat"):
                value = int(value * 32767)
            data += struct.pack("<qqHHi", 0, 0, kind, code, value)
        os.write(self.fd, data + struct.pack("<qqHHi", 0, 0, EV_SYN, 0, 0))

    def unplug(self):
        fcntl.ioctl(self.fd, 0x5502)
        os.close(self.fd)
        os.unlink(self.node)


class FlightStick(UinputPad):
    """The buttons of a gamepad and the ID of a stick, for which SDL has no mapping. Z is a throttle."""

    ABS = dict(lx=(0, -32768, 32767), ly=(1, -32768, 32767), throttle=(2, -32768, 32767),
               rx=(3, -32768, 32767), ry=(4, -32768, 32767), twist=(5, -32768, 32767))

    def __init__(self, vendor, product, name):
        super().__init__(vendor, product, name)
        self.set(throttle=0)


class Wheel(UinputPad):
    """The buttons of a gamepad and the ID of a Logitech G920. Its pedals are at their maximum when released."""

    ABS = dict(lx=(0, 0, 65535), gas=(1, 0, 255), brake=(2, 0, 255), clutch=(5, 0, 255))

    def __init__(self, vendor, product, name):
        super().__init__(vendor, product, name)
        self.set(lx=0, gas=0, brake=0, clutch=0)

    def set(self, **state):
        if "lx" in state:
            state["lx"] = (32768 + int(state["lx"] * 32767)) / 32767
        super().set(**state)


class Pedals(UinputPad):
    """Pedals of their own, on X, Y and Z of a device that SDL takes for a plain joystick. At their maximum when released."""

    ABS = dict(gas=(0, 0, 255), brake=(1, 0, 255), clutch=(2, 0, 255))
    BTN = dict(a=0x120, b=0x121, tr=0x122)  # joystick buttons, or SDL makes a gamepad of it

    def __init__(self, vendor, product, name):
        super().__init__(vendor, product, name)
        self.set(gas=0, brake=0, clutch=0)


# Report 1: X Y Z RZ sticks and RX RY triggers, unsigned bytes, a hat and 12 buttons.
HID_DESCRIPTOR = bytes.fromhex(
    "05010905a1018501"
    "093009310932093509330934150026ff00750895068102"
    "0939150025073500463b016514750495018142"
    "6500050919012 90c150025017501950c8102c0".replace(" ", ""))


class UhidPad:
    """A pad with no kernel driver of its own, read through hidraw."""

    DESCRIPTOR = HID_DESCRIPTOR
    BUTTONS = dict(a=0, b=1, x=2, y=3, tl=4, tr=5, select=6, start=7, thumbl=8, thumbr=9)

    def __init__(self, vendor, product, name):
        self.state = dict(lx=0, ly=0, rx=0, ry=0, lt=0, rt=0, hat_x=0, hat_y=0, throttle=0, twist=0, gas=0, brake=0, clutch=0)
        self.fd = os.open("/dev/uhid", os.O_RDWR | os.O_NONBLOCK)
        uniq = "ferestre-bar-%d" % time.monotonic_ns()
        event = struct.pack("<I128s64s64sHHIIII", 11, name.encode(), b"", uniq.encode(), len(self.DESCRIPTOR),
                            3, vendor, product, 0x110, 0) + self.DESCRIPTOR
        os.write(self.fd, event.ljust(4380, b"\0"))
        for _ in range(200):
            for uevent in glob.glob("/sys/class/hidraw/hidraw*/device/uevent"):
                try:
                    found = uniq in open(uevent).read()
                except OSError:
                    continue
                if found:
                    name = uevent.split("/")[4]
                    self.node = make_node("/dev/" + name, f"/sys/class/hidraw/{name}/dev")
                    return
            time.sleep(0.01)
        raise RuntimeError("no hidraw device")

    def set(self, **state):
        self.state.update(state)
        s = self.state
        stick = lambda v: max(0, min(255, int(128 + v * 127)))
        hats = {(0, 0): 8, (0, -1): 0, (1, -1): 1, (1, 0): 2, (1, 1): 3, (0, 1): 4, (-1, 1): 5, (-1, 0): 6, (-1, -1): 7}
        buttons = sum(1 << bit for name, bit in self.BUTTONS.items() if s.get(name))
        axes = self.axes(s, stick)
        report = struct.pack(f"<{len(axes) + 1}BH", 1, *axes, hats[s["hat_x"], s["hat_y"]] | buttons << 4)
        os.write(self.fd, struct.pack("<IH", 12, len(report)) + report)

    def axes(self, s, stick):
        return (stick(s["lx"]), stick(s["ly"]), stick(s["rx"]), stick(s["ry"]), int(s["lt"] * 255), int(s["rt"] * 255))

    def unplug(self):
        os.write(self.fd, struct.pack("<I", 1))
        os.close(self.fd)
        os.unlink(self.node)


class UhidStick(UhidPad):
    """A joystick: X Y Z RX RY RZ, unsigned, with a throttle on Z and a twist on RZ."""

    DESCRIPTOR = HID_DESCRIPTOR.replace(bytes.fromhex("0905a101"), bytes.fromhex("0904a101")).replace(
        bytes.fromhex("093009310932093509330934"), bytes.fromhex("093009310932093309340935"))

    def axes(self, s, stick):
        return (stick(s["lx"]), stick(s["ly"]), int(s["throttle"] * 255), stick(s["rx"]), stick(s["ry"]), stick(s["twist"]))


class UhidPedals(UhidPad):
    """Pedals of their own: a joystick with X Y Z, at their maximum when released."""

    DESCRIPTOR = UhidStick.DESCRIPTOR.replace(bytes.fromhex("093009310932093309340935"), bytes.fromhex("093009310932")).replace(
        bytes.fromhex("75089506"), bytes.fromhex("75089503"))

    def axes(self, s, stick):
        return tuple(255 - int(s[name] * 255) for name in ("gas", "brake", "clutch"))


# Devices with axes that have no rest position
STICKS = {
    "hidraw-stick": lambda: UhidStick(0x1209, 0x0F01, "Ferestre test HID stick"),
    "hidraw-pedals": lambda: UhidPedals(0x1209, 0x0F01, "Ferestre test HID pedals"),
    "sdl-pedals": lambda: Pedals(0x1209, 0x0F02, "Ferestre test pedals"),
    "sdl-stick": lambda: FlightStick(0x044F, 0x0402, "Ferestre test stick"),
    "sdl-wheel": lambda: Wheel(0x046D, 0xC262, "Ferestre test wheel"),
}
BUSES = {
    "sdl": lambda: UinputPad(0x045E, 0x028E, "Ferestre test pad"),
    "evdev": lambda: UinputPad(0x28DE, 0x11FF, "Microsoft X-Box 360 pad 0"),
    "hidraw": lambda: UhidPad(0x1209, 0x0F01, "Ferestre test HID pad"),
}

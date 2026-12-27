#!/usr/bin/env python3
"""The in-game bar has the controller: check that a Windows program sees nothing of it.

    run.py --wine <runtime>/files --exe padtest.exe --bus sdl|evdev|hidraw|<a joystick> [--cost]

Plugs a virtual pad (virtual_pad.py) into a private /dev, runs padtest.exe in a
new prefix on a private X server, and plays the overlay's part by writing the
"input" file of FERESTRE_BAR_DIR. The joysticks are hidraw-stick, hidraw-pedals,
sdl-stick, sdl-wheel and sdl-pedals. sdl-untouched, sdl-split and evdev-untouched
are pads that nobody touched before the program started. Runs as root in a container that has
/dev/uinput and /dev/uhid and its own /dev; Wine itself runs as user 1000.
README.md has the command.

A test fails if a control that should reach the program doesn't, as well as when
one that shouldn't does, so a dead pad cannot pass.
"""
import argparse
import ctypes
import mmap
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time

import virtual_pad

USER = 1000
SETTLE = 0.35  # seconds for a change to come through


class BarFile:
    """What the launcher creates and the overlay writes."""

    def __init__(self, directory):
        self.path = os.path.join(directory, "input")
        self.paused = 0
        self.beating = True
        self.create()
        threading.Thread(target=self.beat, daemon=True).start()

    def create(self):
        with open(self.path, "wb") as f:
            f.write(struct.pack("<4s3IQ40x", b"FBIN", 1, 0, 0, 0))
        os.chown(self.path, USER, USER)
        with open(self.path, "r+b") as f:
            self.map = mmap.mmap(f.fileno(), 64)

    def beat(self):
        while True:
            if self.beating:
                self.map[16:24] = struct.pack("<Q", time.clock_gettime_ns(time.CLOCK_MONOTONIC))
            time.sleep(0.2)

    def pause(self, paused=1):
        self.map[16:24] = struct.pack("<Q", time.clock_gettime_ns(time.CLOCK_MONOTONIC))
        self.map[8:12] = struct.pack("<I", paused)


class Program:
    """padtest.exe, and the last state each api printed."""

    def __init__(self, session, env):
        self.lines = []
        self.state = {}
        self.process = session.popen([session.wine, session.exe], env, stdout=subprocess.PIPE)
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout:
            api, _, state = line.decode(errors="replace").strip().partition(" ")
            self.lines.append((time.monotonic(), api, state))
            self.state[api] = state

    def since(self, start, apis=None):
        return [line for line in self.lines if line[0] >= start and (apis is None or line[1] in apis)]


class Session:
    def __init__(self, args):
        self.args = args
        self.wine = os.path.join(args.wine, "bin/wine")
        self.server = os.path.join(args.wine, "bin/wineserver")
        self.home = tempfile.mkdtemp(prefix="bar-input-")
        os.chown(self.home, USER, USER)
        self.exe = os.path.join(self.home, "padtest.exe")
        shutil.copy(args.exe, self.exe)
        self.bar_dir = os.path.join(self.home, "bar")
        os.mkdir(self.bar_dir, 0o700)
        os.chown(self.bar_dir, USER, USER)
        self.log = open(os.path.join(self.home, "wine.log"), "wb")
        self.env = dict(HOME=self.home, WINEPREFIX=self.home + "/prefix", PATH=os.environ["PATH"], DISPLAY=":77",
                        WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=", LANG="C.UTF-8",
                        XDG_RUNTIME_DIR=self.home, LD_LIBRARY_PATH=args.wine + "/lib/x86_64-linux-gnu",
                        SDL_JOYSTICK_DISABLE_UDEV="1", WINE_GAMEINPUT="1",
                        PROTON_ENABLE_HIDRAW="0x1209/0x0F01")
        self.x = subprocess.Popen(["Xvfb", ":77", "-screen", "0", "640x480x24", "-nolisten", "tcp"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1)

    def popen(self, command, env, **kwargs):
        return subprocess.Popen(command, env={**self.env, **env}, user=USER, group=USER, extra_groups=[],
                                stderr=self.log, cwd=self.home, **kwargs)

    def stop_wine(self):
        self.popen([self.server, "-k"], {}).wait()
        self.popen([self.server, "-w"], {}).wait()


failures = []


def check(what, good, detail=""):
    print(f"{'ok  ' if good else 'FAIL'} {what}" + (f"  [{detail}]" if detail and not good else ""), flush=True)
    if not good:
        failures.append(what)


def same(state, rest):
    """Before the first report of a new pad, DirectInput and XInput have their own centre, one unit away."""
    if state == rest or "=" not in state:
        return state == rest
    pairs = [(a.split("="), b.split("=")) for a, b in zip(state.split(), rest.split())]
    return all(a[1] == b[1] if a[0] in ("buttons", "pov") else abs(float(a[1]) - float(b[1])) <= 1 and "." not in a[1]
               or a[1].lstrip("-") == b[1].lstrip("-") for a, b in pairs)


class Bus:
    """One bus, with the checks every step uses."""

    def __init__(self, name, session, env):
        self.name = name
        self.is_stick = name in virtual_pad.STICKS
        self.plug = {**virtual_pad.BUSES, **virtual_pad.STICKS}[name]
        self.pad = self.plug()
        self.program = Program(session, env)
        # a plain HID pad has no XInput slot, and GameInput finds pads through XInput
        self.apis = ["dinput", "hid", "raw"] + (
            ["hidget"] if name.startswith("hidraw") else [] if self.is_stick else ["xinput", "gameinput"])
        self.rest = {}

    def wait_ready(self):
        """Press and release until every api has reported, then take that as the pad at rest."""
        deadline = time.monotonic() + 90
        while time.monotonic() < deadline:
            # a stick shows what its axes are by where they are first seen, so don't touch them
            self.pad.set(**(dict(a=1) if self.is_stick else dict(a=1, lt=1, lx=1)))
            time.sleep(0.2)
            self.pad.set(**(dict(a=0) if self.is_stick else dict(a=0, lt=0, lx=0)))
            time.sleep(0.2)
            if all(self.program.state.get(api, "none") != "none" for api in self.apis):
                break
        else:
            sys.exit(f"FAIL {self.name}: the pad never got through, see {self.program.state}")
        # the last one may have opened the pad after the release
        self.pad.set(a=1)
        time.sleep(SETTLE)
        self.pad.set(a=0)
        time.sleep(SETTLE)
        self.rest = {api: self.program.state.get(api) for api in self.apis}

    def moved(self):
        return {api for api in self.apis if self.program.state.get(api) not in ("none", None)
                and not same(self.program.state[api], self.rest[api])}

    def arrives(self, what, **state):
        """A control reaches every api, and goes back to rest."""
        self.pad.set(**state)
        time.sleep(SETTLE)
        missing = set(self.apis) - self.moved()
        self.pad.set(**{name: 0 for name in state})
        time.sleep(SETTLE)
        stuck = self.moved()
        check(f"{self.name}: {what}", not missing and not stuck,
              f"missing in {sorted(missing)}, stuck in {sorted(stuck)}: {self.program.state}")

    def mash(self, seconds):
        end = time.monotonic() + seconds
        i = 0
        while time.monotonic() < end:
            on = i % 2
            self.pad.set(a=on, b=1 - on, x=on, start=1 - on, tl=on, guide=on, lt=on, rt=1 - on, lx=on * 2 - 1,
                         ly=1 - on * 2, rx=on, ry=-on, hat_x=on, hat_y=on - 1)
            i += 1
            time.sleep(0.01)
        self.pad.set(a=0, b=0, x=0, start=0, tl=0, guide=0, lt=0, rt=0, lx=0, ly=0, rx=0, ry=0, hat_x=0, hat_y=0)
        return i

    def silent(self, what, start):
        """Nothing at all was reported since then, in any api."""
        lines = [line for line in self.program.since(start, self.apis) if line[2] != "none"]
        check(f"{self.name}: {what}", not lines, f"{len(lines)} lines, first {lines[:3]}")


def stick_scenario(bus, bar):
    """Axes without a rest position stay where they are, and nothing is stuck after the pause."""
    pad, program = bus.pad, bus.program
    # what stays, and what is let go
    if bus.name == "sdl-wheel":
        kept, released = dict(gas=0.75, brake=0.25), dict(lx=-1)
        axes = ("lx", "gas", "brake", "clutch")
    elif bus.name.endswith("pedals"):
        kept, released = dict(gas=0.75, brake=0.25), {}
        axes = ("gas", "brake", "clutch")
    else:
        kept, released = dict(throttle=0.75), dict(lx=1, ry=-1, twist=-1)
        axes = ("lx", "ly", "throttle", "rx", "ry", "twist")

    def full(axis):
        return {axis: 1 if axis in ("gas", "brake", "clutch", "throttle") else -1}

    def paused_and_back(what):
        bar.pause()
        time.sleep(SETTLE)
        check(f"{bus.name}: {what}: paused", not bus.moved(), f"{program.state}, expected {bus.rest}")
        bar.pause(0)
        time.sleep(0.5)
        check(f"{bus.name}: {what}: resumed", not bus.moved(), f"{program.state}, expected {bus.rest}")

    paused_and_back("untouched")
    for axis in axes:
        # first all the way: SDL takes a first step from an end to the middle for a late start, and drops it
        bus.arrives(f"{axis} arrives, all the way", **full(axis))
        bus.arrives(f"{axis} arrives", **{axis: 0.5})
    paused_and_back("after moving every axis")

    # some of it held, some of it left somewhere
    at_rest = bus.rest
    pad.set(**kept)
    time.sleep(SETTLE)
    check(f"{bus.name}: moved before the pause", bus.moved() == set(bus.apis), str(program.state))
    bus.rest = {api: program.state[api] for api in bus.apis}
    pad.set(a=1, **released)
    time.sleep(SETTLE)
    check(f"{bus.name}: held before the pause", bus.moved() == set(bus.apis), str(program.state))
    bar.pause()
    time.sleep(SETTLE)
    check(f"{bus.name}: pausing releases sticks and buttons, and leaves the others", not bus.moved(),
          f"{program.state}, expected {bus.rest}")
    start = time.monotonic()
    for i in range(100):
        pad.set(a=i % 2, **{axis: (i % 10) / 10 for axis in axes})
        time.sleep(0.01)
    time.sleep(SETTLE)
    bus.silent("nothing arrives while paused", start)
    pad.set(a=0, **{axis: 0 for axis in axes})
    pad.set(**kept)
    time.sleep(SETTLE)
    bar.pause(0)
    time.sleep(SETTLE)
    check(f"{bus.name}: resumed where it was left", not bus.moved(), f"{program.state}, expected {bus.rest}")
    bus.rest = at_rest
    for axis in kept:
        pad.set(**{axis: 0})
    time.sleep(SETTLE)
    check(f"{bus.name}: back at rest", not bus.moved(), f"{program.state}, expected {bus.rest}")
    for axis in axes:
        bus.arrives(f"{axis} still arrives", **{axis: 0.5})

    # a gear lever or a switch is a button that stays on, and is on again after the bar, also the second time
    pad.set(tr=1)
    time.sleep(SETTLE)
    check(f"{bus.name}: switched on before the pause", bus.moved() == set(bus.apis), str(program.state))
    on = {api: program.state[api] for api in bus.apis}
    for what in ("a switch", "the switch, a second time"):
        bar.pause()
        time.sleep(SETTLE)
        check(f"{bus.name}: {what} is off while paused", not bus.moved(), f"{program.state}, expected {bus.rest}")
        pad.set(a=1)
        time.sleep(SETTLE)
        bar.pause(0)
        time.sleep(SETTLE)
        bus.rest = on
        check(f"{bus.name}: {what} is on again, and a button pressed in the bar is hidden", not bus.moved(),
              f"{program.state}, expected {on}")
        pad.set(a=0)
        time.sleep(SETTLE)
        bus.arrives("the button works again", a=1)
        bus.rest = at_rest
    bar.pause()
    time.sleep(SETTLE)
    pad.set(tr=0)
    time.sleep(0.05)
    pad.set(tr=1)
    time.sleep(SETTLE)
    bar.pause(0)
    time.sleep(SETTLE)
    check(f"{bus.name}: switched off and on in the bar, it is hidden", not bus.moved(), f"{program.state}, expected {bus.rest}")
    pad.set(tr=0)
    time.sleep(SETTLE)
    bus.arrives("the switch works again", tr=1)

    # plugged in while paused, untouched but for a button
    bar.pause()
    pad.unplug()
    time.sleep(3)
    check(f"{bus.name}: unplugged", program.state["hid"] == "none", str(program.state))
    start = time.monotonic()
    bus.pad = pad = bus.plug()
    for i in range(100):
        pad.set(a=i % 2)
        time.sleep(0.1)
    pad.set(a=0)
    time.sleep(SETTLE)
    reports = {line[2] for line in program.since(start, ["hid"]) if line[2] != "none"}
    check(f"{bus.name}: only told to be at rest after plugging again", reports == {bus.rest["hid"]}, str(reports))
    check(f"{bus.name}: at rest after plugging again", not bus.moved(), f"{program.state}, expected {bus.rest}")
    bar.pause(0)
    time.sleep(SETTLE)
    for axis in axes:
        bus.arrives(f"{axis} arrives after plugging again and resuming", **full(axis))


def scenario(bus, bar):
    pad, program = bus.pad, bus.program
    everything = dict(a=1, lt=1, rt=1, lx=1, ry=-1, hat_y=-1)

    bus.arrives("button arrives", a=1)
    bus.arrives("trigger arrives", lt=1)
    bus.arrives("stick arrives", lx=-1)
    bus.arrives("d-pad arrives", hat_x=1)

    # pause with everything held
    pad.set(**everything)
    time.sleep(SETTLE)
    check(f"{bus.name}: held before the pause", bus.moved() == set(bus.apis), str(program.state))
    start = time.monotonic()
    bar.pause()
    time.sleep(SETTLE)
    check(f"{bus.name}: pausing releases held buttons, triggers, sticks and d-pad", not bus.moved(),
          f"{ {api: (program.state[api], bus.rest[api]) for api in bus.moved()} }")
    reports = [line for line in program.since(start, ["hid"])]
    check(f"{bus.name}: exactly one neutral report", len(reports) == 1, str(reports))
    if reports:
        print(f"     neutral report after {(reports[0][0] - start) * 1000:.1f} ms")

    start = time.monotonic()
    count = bus.mash(2)
    time.sleep(SETTLE)
    bus.silent(f"nothing arrives while paused ({count} pad changes)", start)

    # resume with a button, a trigger and the d-pad held
    pad.set(b=1, lt=1, hat_x=1)
    time.sleep(SETTLE)
    start = time.monotonic()
    bar.pause(0)
    time.sleep(SETTLE)
    check(f"{bus.name}: held on resume stays hidden", not bus.moved(), str(program.state))
    pad.set(x=1)
    time.sleep(SETTLE)
    check(f"{bus.name}: another button works meanwhile", bus.moved() == set(bus.apis), str(program.state))
    pad.set(x=0)
    time.sleep(SETTLE)
    check(f"{bus.name}: and what is held is still hidden", not bus.moved(), str(program.state))
    pad.set(b=0, lt=0, hat_x=0)
    time.sleep(SETTLE)
    check(f"{bus.name}: letting go shows nothing", not bus.moved(), str(program.state))
    bus.arrives("the same button works again", b=1)
    bus.arrives("the same trigger works again", lt=1)
    bus.arrives("the same d-pad direction works again", hat_x=1)

    # the press that closes the bar gets here just after it closed
    bar.pause()
    time.sleep(SETTLE)
    start = time.monotonic()
    bar.pause(0)
    time.sleep(0.03)
    pad.set(b=1)
    time.sleep(SETTLE)
    check(f"{bus.name}: the press that closed the bar is hidden", not bus.moved(), str(program.state))
    pad.set(b=0)
    time.sleep(SETTLE)
    bus.arrives("and works the next time", b=1)

    # the overlay dies
    bar.pause()
    bar.beating = False
    start = time.monotonic()
    time.sleep(SETTLE)
    pad.set(y=1)
    time.sleep(0.8 - (time.monotonic() - start))
    check(f"{bus.name}: heartbeat 0.8 s old, still paused", not bus.moved(), str(program.state))
    pad.set(y=0)
    time.sleep(1.4 - (time.monotonic() - start))
    bus.arrives("heartbeat over 1 s old, the pad is back", y=1)
    bar.beating = True
    time.sleep(0.5)
    start = time.monotonic()
    bus.mash(0.3)
    time.sleep(SETTLE)
    bus.silent("heartbeat back, paused again", start)

    # the launcher removes the file, and an overlay still has it mapped
    os.unlink(bar.path)
    time.sleep(SETTLE)
    bus.arrives("file gone, the pad is back", y=1)
    bar.create()
    bar.pause()
    time.sleep(SETTLE)
    start = time.monotonic()
    bus.mash(0.3)
    time.sleep(SETTLE)
    bus.silent("new file, paused again", start)

    for what, offset, value in (("magic", 0, b"XXXX"), ("version", 4, b"\2\0\0\0"), ("paused value", 8, b"\7\0\0\0")):
        good = bar.map[offset:offset + 4]
        bar.map[offset:offset + 4] = value
        time.sleep(SETTLE)
        bus.arrives(f"wrong {what}, not paused", y=1)
        bar.map[offset:offset + 4] = good
        time.sleep(SETTLE)
    os.truncate(bar.path, 10)
    time.sleep(SETTLE)
    bus.arrives("file cut short, not paused", y=1)
    os.unlink(bar.path)
    bar.create()
    bar.pause()
    time.sleep(SETTLE)

    # unplugged and plugged again while paused
    start = time.monotonic()
    pad.unplug()
    time.sleep(3)
    gone = {api for api in ("dinput", "hid") if program.state[api] == "none"}
    check(f"{bus.name}: unplugged", gone == {"dinput", "hid"}, str(program.state))
    start = time.monotonic()
    bus.pad = pad = bus.plug()
    for _ in range(80):
        bus.mash(0.1)
        if program.state["dinput"] != "none":
            break
    check(f"{bus.name}: plugged again while paused, and found", program.state["dinput"] != "none")
    bus.mash(3)
    time.sleep(SETTLE)
    for api in ("hid", "raw"):
        reports = [line[2] for line in program.since(start, [api]) if line[2] != "none"]
        check(f"{bus.name}: only told to be at rest after plugging again, {api}",
              set(reports) == {bus.rest[api]}, str(reports[:5]))
        print(f"     {len(reports)} reports")
    check(f"{bus.name}: at rest after plugging again", not bus.moved(), str(program.state))
    pad.set(b=1)
    time.sleep(SETTLE)
    bar.pause(0)
    time.sleep(SETTLE)
    check(f"{bus.name}: button held on resume after plugging again is hidden", not bus.moved(), str(program.state))
    pad.set(b=0)
    time.sleep(SETTLE)
    bus.arrives("button arrives after plugging again and resuming", b=1)
    if bus.name.startswith("hidraw"):
        odd_sizes(bus, bar)


def odd_sizes(bus, bar):
    """Reports that are not as long as the descriptor says. Wine ignores short ones, and the end of long ones."""
    pad = bus.pad
    whole = pad.report
    for size in (0, 1, 5):
        pad.send(whole[:size])
    pad.extra = 40
    bus.arrives("too long a report arrives", a=1)
    bar.pause()
    time.sleep(SETTLE)
    start = time.monotonic()
    pad.set(a=1, lx=1)
    pad.send(whole[:1])
    pad.set(a=0, lx=0)
    time.sleep(SETTLE)
    bus.silent("nothing of too long and too short a report arrives while paused", start)
    bar.pause(0)
    time.sleep(SETTLE)
    bus.arrives("too long a report arrives after the pause", a=1)
    pad.extra = 0
    bus.arrives("the right length still arrives", a=1)


def untouched_scenario(name, session, bar):
    """The left stick of a pad that says it is a joystick is let go for the game, also when the first that Wine
    hears of the pad is a push of the stick, or a button."""
    split = name == "sdl-split"
    if split:
        key = r"HKLM\System\CurrentControlSet\Services\winebus"
        session.popen([session.wine, "reg", "add", key, "/v", "Split Controllers", "/t", "REG_DWORD", "/d", "1", "/f"],
                      {}, stdout=subprocess.DEVNULL).wait()
        session.stop_wine()

    # the button of a split controller is on its first half, and the stick on the second
    for first in ("stick",) if split else ("stick", "button"):
        pad = virtual_pad.UNTOUCHED[name]()
        program = Program(session, {"FERESTRE_BAR_DIR": session.bar_dir})
        deadline = time.monotonic() + 90
        while program.state.get("dinput", "none") == "none":
            if time.monotonic() > deadline:
                sys.exit(f"FAIL {name}: the pad was not found, see {program.state}")
            time.sleep(0.1)
        time.sleep(2)

        def stick(what, x, y):
            """X and Y, 0 to 255. Raw input has the reports of both halves of a split controller."""
            time.sleep(SETTLE)
            if split:
                raw = bytes.fromhex(program.state.get("raw", ""))[1:].ljust(8, b"\0")
                seen = [(value + 32768) / 257 for value in struct.unpack_from("<2i", raw)]
            else:
                seen = [int(value) / 257 for value in re.findall(r"\b[xy]=(\d+)", program.state["dinput"])]
            check(f"{name}, {first} first: {what}", all(abs(a - b) <= 1 for a, b in zip(seen, (x, y))),
                  f"{seen}, expected {x} {y}, {program.state}")

        if first == "button":
            pad.set(a=1)
            pad.set(a=0)
        for again in ("", ", again"):
            pad.set(lx=0.3)
            time.sleep(0.02)
            pad.set(lx=1)
            stick("the stick arrives" + again, 255, 128)
            bar.pause()
            stick("pausing releases it" + again, 128, 128)
            pad.set(lx=0)
            time.sleep(0.02)
            pad.set(ly=1)
            stick("still released" + again, 128, 128)
            bar.pause(0)
            stick("resumed" + again, 128, 255)
            pad.set(ly=0)
            stick("let go" + again, 128, 128)
        pad.unplug()
        session.stop_wine()


def keyboard(program, bar):
    """Keys typed on the private X server still arrive while paused."""
    x = ctypes.CDLL("libX11.so.6")
    xtst = ctypes.CDLL("libXtst.so.6")
    x.XOpenDisplay.restype = ctypes.c_void_p
    display = ctypes.c_void_p(x.XOpenDisplay(b":77"))
    bar.pause()
    time.sleep(SETTLE)
    code = x.XKeysymToKeycode(display, ctypes.c_ulong(ord("k")))
    for down in (1, 0):
        xtst.XTestFakeKeyEvent(display, code, down, ctypes.c_ulong(0))
        x.XFlush(display)
        time.sleep(SETTLE)
    keys = [line[2] for line in program.lines if line[1] == "key"]
    check("keyboard arrives while paused", keys[-2:] == ["down 4b", "up 4b"], str(keys))
    bar.pause(0)
    time.sleep(SETTLE)


def mouse(program, bar):
    """The bar has the pointer grabbed on the private X server, and the game sees nothing of the mouse."""
    x = ctypes.CDLL("libX11.so.6")
    xtst = ctypes.CDLL("libXtst.so.6")
    x.XOpenDisplay.restype = ctypes.c_void_p
    x.XDefaultRootWindow.restype = ctypes.c_ulong
    display = ctypes.c_void_p(x.XOpenDisplay(b":77"))
    none = ctypes.c_ulong(0)
    root = ctypes.c_ulong(x.XDefaultRootWindow(display))
    x.XCreateSimpleWindow.restype = ctypes.c_ulong
    window = ctypes.c_ulong(x.XCreateSimpleWindow(display, root, 639, 479, 1, 1, 0, none, none))
    x.XMapWindow(display, window)
    focus, revert = ctypes.c_ulong(0), ctypes.c_int(0)

    def sync():
        x.XSync(display, 0)

    def move(dx):
        xtst.XTestFakeRelativeMotionEvent(display, dx, 0, none)
        sync()

    def button(down):
        xtst.XTestFakeButtonEvent(display, 1, down, none)
        sync()
        time.sleep(SETTLE)

    def send_press():
        """A ButtonPress for the window that the pointer is in."""
        child, at = root, [ctypes.c_int(0) for _ in range(4)]
        found, inside, mask = ctypes.c_ulong(0), ctypes.c_ulong(0), ctypes.c_uint(0)
        while child.value:
            target = child
            x.XQueryPointer(display, target, ctypes.byref(found), ctypes.byref(inside), *map(ctypes.byref, at),
                            ctypes.byref(mask))
            child = ctypes.c_ulong(inside.value)
        event = struct.pack("@iLiPLLLLiiiiIIi", 4, 0, 1, display.value, target.value, root.value, 0, 0,
                            at[2].value, at[3].value, at[0].value, at[1].value, 0, 1, 1)
        x.XSendEvent(display, target, 0, ctypes.c_long(0), ctypes.create_string_buffer(event, 192))
        sync()

    def take_pointer():
        events = 1 << 2 | 1 << 3 | 1 << 6  # ButtonPress, ButtonRelease, PointerMotion
        deadline = time.monotonic() + 2
        while x.XGrabPointer(display, window, 0, events, 1, 1, none, none, none):
            if time.monotonic() > deadline:
                check("mouse: the bar gets the pointer", False)
                break
            time.sleep(0.02)

    def open_bar():
        bar.pause()
        x.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert))
        x.XSetInputFocus(display, window, 1, none)
        take_pointer()
        time.sleep(0.05)

    def close_bar():
        x.XUngrabPointer(display, none)
        x.XSetInputFocus(display, focus, revert, none)
        sync()
        time.sleep(0.05)
        bar.pause(0)
        time.sleep(SETTLE)

    def seen(start):
        return [f"{api} {state}" for _, api, state in program.since(start, ["mouse", "click", "down"])]

    xtst.XTestFakeMotionEvent(display, -1, 200, 200, none)
    sync()
    time.sleep(SETTLE)
    button(1)
    button(0)  # the first click only gives the window the focus
    click = {"mouse 1", "click 1", "down 1", "mouse 2", "click 0", "down 0"}

    start = time.monotonic()
    button(1)
    button(0)
    move(5)
    time.sleep(SETTLE)
    check("mouse: a click and a movement arrive", {*click, "mouse move"} <= set(seen(start)), str(seen(start)))

    # Without a window manager the server gives the game a grab for as long as the button is down, and the bar would
    # wait for the end of it. So take the pointer first, and pass the press on.
    take_pointer()
    xtst.XTestFakeButtonEvent(display, 1, 1, none)
    send_press()
    time.sleep(SETTLE)
    check("mouse: held before the pause", program.state.get("down") == "1", str(program.state))
    start = time.monotonic()
    open_bar()
    button(0)
    lines = seen(start)
    check("mouse: what is let go in the bar comes up", {"mouse 2", "click 0", "down 0"} <= set(lines), str(lines))
    check("mouse: once", all(lines.count(line) == 1 for line in ("mouse 2", "click 0")), str(lines))
    start = time.monotonic()
    button(1)
    button(0)
    move(5)
    time.sleep(SETTLE)
    check("mouse: nothing arrives while paused", not seen(start), str(seen(start)))

    # a heartbeat can be written at any time, also while the driver looks at it
    bar.beating = False
    time.sleep(0.25)
    writer = subprocess.Popen([sys.executable, "-c", """import mmap, struct, sys, time
with open(sys.argv[1], "r+b") as f:
    beat = mmap.mmap(f.fileno(), 64)
while True:
    beat[16:24] = struct.pack("<Q", time.clock_gettime_ns(time.CLOCK_MONOTONIC))
""", bar.path])
    time.sleep(0.2)
    start = time.monotonic()
    count = 0
    while time.monotonic() - start < 4:
        move(1 if count % 2 else -1)
        count += 1
        time.sleep(0.0005)
    writer.kill()
    writer.wait()
    bar.beating = True
    time.sleep(SETTLE)
    lines = seen(start)
    check(f"mouse: nor with a heartbeat at every moment ({count} moves)", not lines, f"{len(lines)} lines")
    close_bar()

    start = time.monotonic()
    move(5)
    button(1)
    button(0)
    check("mouse: works after the bar", {*click, "mouse move"} <= set(seen(start)), str(seen(start)))


def winedevice_pids():
    found = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            if b"winedevice.exe" in open(f"/proc/{pid}/cmdline", "rb").read():
                found.append(pid)
        except OSError:
            pass
    if not found:
        sys.exit("FAIL no winedevice.exe")
    return found


def cost(bus, label):
    """Processor time of the driver processes, for 10 s of a pad at 1000 Hz."""
    def used():
        return sum(int(open(f"/proc/{pid}/task/{task}/schedstat").read().split()[0])
                   for pid in winedevice_pids() for task in os.listdir(f"/proc/{pid}/task")) / 1e6

    for step in ("idle", "1000 Hz"):
        before, start, sent = used(), time.monotonic(), 0
        while time.monotonic() - start < 10:
            if step != "idle":
                bus.pad.set(lx=(sent % 200) / 200)
                sent += 1
            time.sleep(max(0, start + (sent if step != "idle" else 10000) / 1000 - time.monotonic()))
        print(f"cost {bus.name} {label} {step}: {used() - before:.0f} ms of processor time in 10 s, {sent} changes", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--wine", required=True)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--bus", required=True, choices=[*virtual_pad.BUSES, *virtual_pad.STICKS, *virtual_pad.UNTOUCHED])
    parser.add_argument("--cost", action="store_true", help="only measure processor time")
    parser.add_argument("--trace", action="store_true", help="keep a +hid trace in the printed directory")
    args = parser.parse_args()

    session = Session(args)
    print("files in", session.home)
    if not os.path.exists("/etc/machine-id"):  # Wine names the computer after it
        with open("/etc/machine-id", "w") as f:
            f.write("0" * 31 + "1\n")
    session.popen([session.wine, "wineboot", "-i"], {}).wait()
    session.stop_wine()
    bar = BarFile(session.bar_dir)
    enabled = {"FERESTRE_BAR_DIR": session.bar_dir}
    if args.trace:
        enabled["WINEDEBUG"] = "trace+hid"

    if args.bus in virtual_pad.UNTOUCHED:
        untouched_scenario(args.bus, session, bar)
        session.x.terminate()
        print(f"{len(failures)} failed")
        return 1 if failures else 0

    # Without the variable nothing is held, whatever the file says.
    bus = Bus(args.bus, session, {})
    bus.wait_ready()
    bar.pause()
    time.sleep(SETTLE)
    if args.cost:
        cost(bus, "bar disabled")
        bar.pause(0)
    else:
        bus.arrives("bar disabled, paused file ignored", a=1)
        # The driver belongs to the prefix, not to the program.
        late = Bus.__new__(Bus)
        late.__dict__.update(bus.__dict__)
        late.program = Program(session, enabled)
        late.wait_ready()
        late.arrives("KNOWN LIMIT: variable only on a later program of a running prefix, not held", a=1)
        bar.pause(0)
    bus.pad.unplug()
    session.stop_wine()

    bus = Bus(args.bus, session, enabled)
    bus.wait_ready()
    if args.cost:
        cost(bus, "bar enabled")
    else:
        print("at rest:", *(f"\n     {api}: {state}" for api, state in bus.rest.items()))
        (stick_scenario if bus.is_stick else scenario)(bus, bar)
        keyboard(bus.program, bar)
        mouse(bus.program, bar)
    bus.pad.unplug()
    session.stop_wine()
    session.x.terminate()

    if args.trace:
        log = open(session.log.name, errors="replace").read()
        for line in sorted(set(re.findall(r"(?:controller id \d+|joystick id \d+|node \S+), .*desc \{vid.*\}|holding gamepad.*|creating .*device .*", log))):
            print("trace:", line)
    print(f"{len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

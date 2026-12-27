# In-game bar input tests

While Ferestre's in-game bar is open, `winebus.sys` keeps gamepad input from the
game. `dlls/winebus.sys/bar_state.c` says how it knows, `pad_filter.c` how it
releases and holds the controls. Nothing here is built with Wine.

- `run.py` plugs in a virtual gamepad (`virtual_pad.py`) and checks what a
  Windows program (`padtest.c`) sees through XInput, DirectInput, GameInput,
  raw input and HID: before, during and after a pause, with a dead overlay, a
  missing or broken file, and the pad unplugged and plugged again. One bus per
  run: `sdl`, `evdev` (the pad of Steam Input) or `hidraw`. `--cost` measures
  processor time instead, `--trace` shows which bus Wine used.
  `hidraw-stick`, `sdl-stick` and `sdl-wheel` plug in a joystick, a flight stick
  and a wheel instead, `hidraw-pedals` and `sdl-pedals` pedals of their own:
  throttles and pedals have no rest position that the driver could know, so they
  stay where they are during the pause. A gear lever or a switch that was on
  before it is on again afterwards.
  `sdl-untouched`, `sdl-split` and `evdev-untouched` are pads that nobody has
  touched since they were plugged in, for which the kernel has every axis at 0.
  `hidraw-no-id` has no id in its reports. Both `hidraw` pads also send reports
  that are longer and shorter than their descriptor says.
  Each run also uses the keyboard and the mouse of its private X server, for
  what `dlls/winex11.drv/bar.c` does: the mouse is the bar's while it is open.
- `filter_test.c` checks `pad_filter.c` against the reports of DualShock 4,
  DualSense and Xbox pads over Bluetooth, written from their documented layout,
  and of sticks, wheels, pedals and arrays of buttons.

They need a Wine tree or runtime with the `winebus` to test, and run as root in a
container with its own `/dev`, so that Wine finds no real device. Never pass
the machine's `/dev/input` in.

```sh
x86_64-w64-mingw32-gcc -O1 -Wall -o padtest.exe padtest.c \
    -lxinput -ldinput8 -ldxguid -lhid -lsetupapi -luser32 -lole32

hidraw=$(awk '$2 == "hidraw" { print $1 }' /proc/devices)
docker run --rm --network none --device /dev/uinput --device /dev/uhid \
    --device-cgroup-rule 'c 13:* rmw' --device-cgroup-rule "c $hidraw:* rmw" \
    -v <runtime>/files:/rt:ro -v "$PWD":/t:ro -e PYTHONDONTWRITEBYTECODE=1 \
    <Proton SDK image> python3 -u /t/run.py --wine /rt --exe /t/padtest.exe --bus sdl
```

`filter_test.c` links with the object of a build tree, and runs in any prefix:

```sh
x86_64-w64-mingw32-gcc -O1 -Wall -o filter_test.exe filter_test.c \
    <build>/dlls/winebus.sys/x86_64-windows/pad_filter.o -I<build>/include -I../../include
wine filter_test.exe
```

# Memory tests

Checks that Wine does not read past the end of its memory, and gives back what
it no longer needs. Nothing here is built with Wine.

- `memory_test.c` is the Windows program. `memory_test.exe NAME` runs one check:
  - `http`: a plain HTTP connection that breaks or goes silent in the middle of
    an answer, after which the program asks for more or sends its request again.
  - `refused`, `early`, `record`: HTTPS servers with a refused certificate, with
    much data right behind the handshake, and with a TLS record of a false length.
  - `icon`, `surface`: window icons, and Direct3D windows that change size or are
    hidden and shown, on Wayland.
  - `modes`: changes of the display mode.
  - `caption`: the height of title bars without FreeType.
  - `hid`: report descriptors that end within an item.
  - `gameinput`: `gameinput.dll` freed after a reading of the mouse.
- `server.py` has the servers for them, on this machine only.
- `run.sh` runs them all on a runtime, or those that are named.

Run it as root in a container with the programs that `run.sh` names:

```sh
tools/memory-test/run.sh /path/to/runtime/files /path/to/build/include/gameinput.h
```

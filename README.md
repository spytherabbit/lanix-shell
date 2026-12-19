# lanix-shell v0.1

Lightweight, pure-C tablet desktop shell for **Debian 12 (`armhf`)** running on **Xorg 2D (`fbdev`)**, built for low-RAM ARM tablets such as the **Lanix Ilium Pad E7** (RK3126C, `armv7l`, `1024x600`, 1 GB RAM, kernel 4.4.103 with `# CONFIG_VT is not set`).

- **License:** MIT (`LICENSE`)
- **Dependencies:** Only `libX11` and `libXtst` (zero GTK/Qt/Cairo/JSON/TOML bloat)
- **Memory footprint:** A few MB of RSS

## Features in v0.1

- **Top bar (40px, 1024x600-friendly):** `Apps` drawer toggle, `KB` virtual keyboard toggle, active window title + window switcher + `X` close button, clock (`HH:MM`), brightness `-`/`+`, Wi-Fi status, battery `%`/charging, and `Power` modes button.
- **Built-in lightweight tablet WM:** Automatically manages and maximizes opened X11 windows to the usable area below the top bar (and resizes them above the on-screen keyboard when visible). Cleanly yields if another WM is already running.
- **App Drawer (`apps.conf`):** Touch-friendly 4-column tile grid launching apps non-blockingly (`fork` + `setsid` + `execvp`).
- **Universal On-Screen Keyboard (`XTest`):** Non-focus-stealing bottom keyboard (`QWERTY` + `Shift` + `123`/symbols/arrows + `Esc`, `Tab`, `Ctrl`, `Bksp`, `Enter`, `Space`) that types into any focused X11 application.
- **Atomic `key=value` Config Parser:** Single-pass C parser storing user settings in `$XDG_CONFIG_HOME/lanix-shell/` (`~/.config/lanix-shell/`) with atomic writes (`.tmp` -> `fsync()` -> `rename()`) and automatic `.bak` backup & recovery for microUSB power-cut resilience.
- **Safe Power & Boot Modes (`modes.conf`):** Parses commands directly into `argv[]` without `/bin/sh -c`, rejects dangerous shell metacharacters (`; | & ` $ > <`), runs `sync()` before critical actions, enforces a 600ms touch debounce cooldown, and offers a confirmation dialog with a persistent *"No volver a mostrar"* checkbox.

## VT-less Xorg (`# CONFIG_VT is not set`)

On Rockchip 4.4 Android kernels built without `CONFIG_VT`, `/dev/tty0` does not exist. In Debian 12's Xorg 21.1.7 (`lnx_init.c`), passing `vt1 -sharevts -novtswitch -keeptty` skips `/dev/tty0` and all VT switching ioctls; `init/lanix-gui` creates a harmless `/dev/tty1 -> /dev/null` symlink only when `/dev/tty1` is missing so `xf86OpenConsole()` succeeds cleanly. Input is bound explicitly to `/dev/input/event0` via `evdev` with `Option "AutoAddDevices" "false"`.

## Build & Test

```sh
make          # native build
make test     # run unit tests (config parser, atomic .bak recovery, validator, debounce)
make CROSS_COMPILE=arm-linux-gnueabihf-   # cross-compile for Debian 12 armhf
```

## Roadmap — v0.2 (`lanix-lock`)

Planned next modular milestone:
- Adaptive lock screen (`lanix-lock`) with strict X11 input grab, salted iterated credential hashing (PBKDF2/Argon2), idle timer, and **an emergency unlock button enabled by default during alpha/beta** so hardware testing never locks out the device.
- Hardware-verified suspend/wake handling for the `gslX680` touchscreen.

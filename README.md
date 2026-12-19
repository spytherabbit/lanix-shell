# lanix-shell — Launcher modular para Lanix Ilium Pad E7

Este es el **repositorio unificado del ecosistema del launcher de la Lanix**: aquí vive **`lanix-shell`** (el escritorio/launcher táctil) y aquí se irán sumando **`lanix-lock`** (pantalla de bloqueo) y los demás módulos.

`lanix-shell` es un escritorio ligero escrito en **C99 puro** para **Debian 12 (`armhf`)** sobre **Xorg 2D**, probado en hardware en la **Lanix Ilium Pad E7** (Rockchip RK3126C, `armv7l`, pantalla `1024x600`, 1 GB de RAM, kernel 4.4.103 sin consolas virtuales).

- **Licencia:** MIT (`LICENSE`)
- **Dependencias:** solo `libX11` y `libXtst`
- **Consumo:** ~**1.1 MB de RSS** en la RK3126C
- **Versión estable actual:** [v0.1.1](https://github.com/wImao/lanix-shell/releases/tag/v0.1.1) (la única publicada en Releases)

## Componentes

| Componente | Estado |
|---|---|
| `lanix-shell` — barra superior, menú de apps, teclado en pantalla, gestor de ventanas y modos de energía | ✅ v0.1.1 |
| `lanix-lock` — pantalla de bloqueo + suspensión (con botón de desbloqueo de emergencia) | 🔜 previsto para v0.2 |
| Módulos adicionales | 🔜 más adelante |

## Características de v0.1.1

- **Barra superior táctil (40 px):** `Apps`, `KB` (teclado en pantalla), título de la ventana activa + selector de ventanas + `X`, reloj, brillo `-`/`+`, estado de Wi-Fi, batería `%`/carga y `Power`.
- **`backlight_max=128`:** escala configurable del brillo en `config.conf`. En la Lanix E7 el panel llega a su brillo real máximo cerca del 50 % del valor crudo (`~128/255`), así que con este valor el `%` mostrado y los pasos `-`/`+` coinciden con el brillo real.
- **Reinicio real a `recovery` y `loader`:** los destinos integrados `builtin:recovery` y `builtin:loader` hacen `sync()` y llaman directo a `syscall(SYS_reboot, LINUX_REBOOT_CMD_RESTART2, ...)`, porque el `/sbin/reboot` de sysvinit de Debian ignora el argumento.
- **Apps predeterminadas configurables:** el menú `Apps` tiene una fila superior **Apps principales** (`Terminal`, `Archivos`, `Navegador`, `Editor`, `Red`) y un botón **Predeterminadas** para cambiar cada rol, mostrando solo las apps realmente instaladas en `$PATH` y marcando `(no inst.)` las que faltan.
- **Ventanas flotantes movibles y redimensionables:** barra de título táctil de 28 px para arrastrar, botones `[M]` (maximizar/restaurar) y `[X]` (cerrar), y esquina inferior derecha para redimensionar.
- **Teclado en pantalla universal (`XTest`):** teclado inferior que no roba el foco y escribe en cualquier aplicación X11 enfocada.
- **Configuración atómica `clave=valor`:** parser en C de una sola pasada; los ajustes del usuario se guardan en `~/.config/lanix-shell/` con escritura atómica (`.tmp` → `fsync()` → `rename()`) y respaldo/recuperación automática `.bak` (pensada para cortes de energía del microUSB).
- **Modos de energía y arranque seguros (`modes.conf`):** los comandos se pasan a `argv[]` sin `/bin/sh -c`, se rechazan metacaracteres de shell (`; | & \` $ > <`), se ejecuta `sync()` antes de acciones críticas y cada acción pide **confirmación** en un diálogo con casilla *"No volver a mostrar"*.
- **Config de Xorg verificada en hardware:** `xorg/10-lanix-fbdev.conf` usa `modesetting` (`/dev/dri/card0`) + `libinput` sobre `/dev/input/event0`, con DPMS desactivado.

## Capturas

| Menú de apps | Ventana flotante | Confirmación de modos |
|---|---|---|
| ![Menú de apps](screenshots/v011_drawer.png) | ![Ventana flotante](screenshots/v011_floating.png) | ![Confirmación](screenshots/v011_modes_confirm.png) |

## Instalación

### a) Desde el paquete `lanix-shell-v0.1.1.tar` (Debian 12 en la microSD)

Requisitos en la tablet: Debian 12 (SD) con Xorg, `xserver-xorg-video-modesetting`, `xserver-xorg-input-libinput` y `xterm`.

1. Descarga `lanix-shell-v0.1.1.tar` desde [Releases](https://github.com/wImao/lanix-shell/releases/tag/v0.1.1) y verifica su SHA-256:

   ```sh
   sha256sum lanix-shell-v0.1.1.tar
   # fbd3d7da24a96c162125f29bf2a0163a504bf2df48023ff0157265d0787442f4
   ```

2. Copia el `.tar` a la tablet (por ejemplo a `/mnt/sd/` en la microSD FAT32, o a `/tmp/` por `scp`) y extráelo:

   ```sh
   mkdir -p /tmp/lanix-v011
   tar -xf /mnt/sd/lanix-shell-v0.1.1.tar -C /tmp/lanix-v011
   cd /tmp/lanix-v011
   ```

3. Instala el binario `armhf`, las configuraciones, la config de Xorg (`modesetting` + `libinput` para el táctil `gslX680-d708` en `/dev/input/event0`) y el servicio de arranque:

   ```sh
   install -Dm755 lanix-shell-armhf /usr/local/bin/lanix-shell
   install -Dm644 config/config.conf /etc/lanix-shell/config.conf
   install -Dm644 config/apps.conf   /etc/lanix-shell/apps.conf
   install -Dm644 config/modes.conf  /etc/lanix-shell/modes.conf
   install -Dm644 xorg/10-lanix-fbdev.conf /etc/X11/xorg.conf.d/10-lanix-fbdev.conf
   install -Dm755 init/lanix-gui /etc/init.d/lanix-gui
   update-rc.d lanix-gui defaults
   sync
   /etc/init.d/lanix-gui restart
   ```

   > Si ya tenías una copia de usuario de una versión anterior en `/root/.config/lanix-shell/`, esa copia tiene prioridad sobre `/etc/lanix-shell/`. Para usar los valores nuevos de v0.1.1:
   > ```sh
   > cp -f config/modes.conf  /root/.config/lanix-shell/modes.conf
   > cp -f config/config.conf /root/.config/lanix-shell/config.conf
   > ```

   El kernel 4.4.103 no tiene consolas virtuales (`# CONFIG_VT is not set`). `init/lanix-gui` arranca Xorg **sin VT** (`:0 vt1 -sharevts -novtswitch -keeptty`) y, solo si falta, crea el enlace `/dev/tty1 -> /dev/null` para que Xorg inicie correctamente.

### b) Compilar desde el código fuente

En la propia tablet (Debian 12 `armhf`):

```sh
apt-get install --no-install-recommends -y gcc make libc6-dev libx11-dev libxtst-dev && apt-get clean
git clone https://github.com/wImao/lanix-shell.git
cd lanix-shell
make
make test
make install
```

Compilación cruzada desde una PC x86_64:

```sh
sudo apt-get install gcc-arm-linux-gnueabihf libx11-dev libxtst-dev   # cabeceras; enlaza contra libX11/libXtst armhf
make CROSS_COMPILE=arm-linux-gnueabihf-
```

Después copia `lanix-shell` a `/usr/local/bin/` y los archivos de `config/`, `xorg/` e `init/` como en el apartado (a).

## Configuración

- `/etc/lanix-shell/config.conf` — opciones generales (`backlight_max`, apps predeterminadas, rutas de batería/brillo).
- `/etc/lanix-shell/apps.conf` — accesos extra del menú de apps.
- `/etc/lanix-shell/modes.conf` — acciones del menú `Power`.
- Copia de usuario (tiene prioridad): `~/.config/lanix-shell/`.

## ⚠️ Advertencias y errores conocidos / pendientes por corregir

- **Brillo:** el brillo real de la Lanix E7 llega al 100 % físico cerca del **50 %** del valor crudo; por eso `config.conf` trae `backlight_max=128`.
- **`lanix-lock` todavía no está incluido:** la pantalla de bloqueo y la suspensión están previstas para **v0.2**, así que por ahora el sistema arranca directo en `lanix-shell`.
- **Mejoras táctiles pendientes:**
  - Botones universales de **scroll** (para terminales y cualquier app).
  - **Letras más grandes** en el teclado en pantalla.
  - **Persistencia del brillo** entre sesiones (recordar el último nivel).
  - **Auto-repetición** continua al mantener presionado `Bksp`.
  - **Flechas de navegación** en 4 direcciones (`↑` `↓` `←` `→`) y el carácter `|` en los símbolos del teclado.
  - Evitar que el apagado de pantalla por inactividad (**DPMS**) de Xorg apague la pantalla.
- **Fondos animados:** no se soportan por diseño, para cuidar la batería (todo se dibuja por CPU).
- **Apps de ejemplo:** `Archivos`, `Navegador`, `Editor` y `Red` aparecen como `(no inst.)` hasta que instales esas apps (por ejemplo `pcmanfm`, `netsurf-gtk`, `nano`, `nmtui`).

## Historial

- **v0.1** — primera versión: barra superior, menú de apps, teclado `XTest`, gestor de ventanas maximizado, configuración atómica con `.bak` y modos seguros con confirmación. (Etiquetada en git, sin Release.)
- **v0.1.1** — `backlight_max`, `builtin:recovery`/`builtin:loader`, apps predeterminadas configurables, ventanas flotantes y config de Xorg `modesetting` + `libinput`. **Versión estable en Releases.**

## Proyectos relacionados

- [lanix-e7-debian](https://github.com/wImao/lanix-e7-debian) — Debian 12 para Lanix Ilium Pad E7 (SD)
- [lanix-e7-hybrid-boot](https://github.com/wImao/lanix-e7-hybrid-boot) — arranque híbrido Linux/Android desde microSD
- [lanix-e7-twrp](https://github.com/wImao/lanix-e7-twrp) — TWRP 8.1 para Lanix Ilium Pad E7

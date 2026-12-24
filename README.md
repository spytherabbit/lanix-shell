# lanix-shell — Launcher modular para Lanix Ilium Pad E7

> ⚠️ **Requisito previo y descargo de responsabilidad**
>
> - **Bootloader desbloqueado:** para flashear imágenes de arranque (`boot`) o recuperación (`recovery`) necesitas tener el **bootloader desbloqueado** (o acceso de flasheo en modo Loader/Maskrom) y un respaldo previo de tus particiones originales.
> - **Descargo de responsabilidad:** este proyecto se entrega tal cual, con fines experimentales y educativos. **No nos hacemos responsables** de *hardbricks*, tarjetas microSD muertas, corrupción de archivos, particiones perdidas, pérdida de datos, dispositivos explosivos, guerras termonucleares ni de que te quedes sin alarma para ir al trabajo. Si decides usarlo, lo haces **bajo tu propio riesgo**.

Este es el **repositorio unificado del ecosistema del launcher de la Lanix**: aquí vive **`lanix-shell`** (el escritorio/launcher táctil) y aquí se irán sumando **`lanix-lock`** (pantalla de bloqueo) y los demás módulos.

`lanix-shell` es un escritorio ligero escrito en **C99 puro** para **Debian 12 (`armhf`)** sobre **Xorg 2D**, probado en hardware en la **Lanix Ilium Pad E7** (Rockchip RK3126C, `armv7l`, pantalla `1024x600`, 1 GB de RAM, kernel 4.4.103 sin consolas virtuales).

- **Licencia:** MIT (`LICENSE`)
- **Dependencias:** solo `libX11` y `libXtst`
- **Consumo:** ~**1.1 MB de RSS** en la RK3126C
- **Versión estable actual:** [v0.1.2](https://github.com/spytherabbit/lanix-shell/releases/tag/v0.1.2)

## Componentes

| Componente | Estado |
|---|---|
| `lanix-shell` — barra superior, menú de apps, teclado en pantalla, gestor de ventanas y modos de energía | ✅ v0.1.2 |
| `lanix-lock` — pantalla de bloqueo + suspensión (con botón de desbloqueo de emergencia) | 🔜 previsto para v0.2 |
| Módulos adicionales | 🔜 más adelante |

## Novedades de v0.1.2

- **Botones universales de scroll ▲ / ▼** en la barra superior, siempre visibles aunque el teclado esté cerrado. Envían la rueda del ratón (Button 4 / Button 5) al centro de la ventana activa mediante `XTest`, guardando y restaurando la posición del puntero, así funcionan en terminales, navegadores, editores, etc. Un toque = un paso; si mantienes presionado, se repite (primer paso extra a los ~350 ms y luego cada ~90 ms) hasta soltar o deslizar el dedo fuera del botón.
- **Letras más grandes en el teclado en pantalla:** las teclas usan una fuente monoespaciada **negrita** integrada en el binario (mapa de bits de 16x32 px, derivada de DejaVu Sans Mono Bold), así se ven grandes y nítidas en la pantalla de 7" aunque el sistema no tenga fuentes X grandes instaladas.
- **Brillo persistente entre sesiones:** el último nivel se guarda como `brightness=<1..100>` en `config.conf` con la escritura atómica (`.tmp` → `fsync()` → `rename()` + `.bak`), ~0.8 s después del último cambio con `-`/`+` y al salir, y se restaura al arrancar aplicando `backlight_max` (128 en la Lanix E7).
- **Auto-repetición de `Bksp`:** al mantener presionado `Bksp` se envía BackSpace de inmediato y, tras ~350 ms, se repite cada ~70 ms hasta soltar o sacar el dedo de la tecla. No bloquea el bucle principal (usa el tiempo de espera de `select()`).
- **Flechas en 4 direcciones** `←` `↓` `↑` `→` dibujadas como flechas en las dos capas del teclado (letras y símbolos), también con auto-repetición al mantener.
- **Tecla `|`** propia en la capa de símbolos (`123`).
- **Sin apagado de pantalla por inactividad:** la config de Xorg añade `Option "DPMS" "false"`, `init/lanix-gui` ejecuta `xset s off -dpms s noblank` si `xset` está instalado, y `lanix-shell` desactiva el salvapantallas de X con `XSetScreenSaver()`.

## Características de v0.1.1 (se mantienen)

- **Barra superior táctil (40 px):** `Apps`, `KB` (teclado en pantalla), scroll ▲ / ▼, título de la ventana activa + selector de ventanas + `X`, reloj, brillo `-`/`+`, estado de Wi-Fi, batería `%`/carga y `Power`.
- **`backlight_max=128`:** escala configurable del brillo en `config.conf`. En la Lanix E7 el panel llega a su brillo real máximo cerca del 50 % del valor crudo (`~128/255`), así que con este valor el `%` mostrado y los pasos `-`/`+` coinciden con el brillo real.
- **Reinicio real a `recovery` y `loader`:** los destinos integrados `builtin:recovery` y `builtin:loader` hacen `sync()` y llaman directo a `syscall(SYS_reboot, LINUX_REBOOT_CMD_RESTART2, ...)`, porque el `/sbin/reboot` de sysvinit de Debian ignora el argumento.
- **Apps predeterminadas configurables:** el menú `Apps` tiene una fila superior **Apps principales** (`Terminal`, `Archivos`, `Navegador`, `Editor`, `Red`) y un botón **Predeterminadas** para cambiar cada rol, mostrando solo las apps realmente instaladas en `$PATH` y marcando `(no inst.)` las que faltan.
- **Ventanas flotantes movibles y redimensionables:** barra de título táctil de 28 px para arrastrar, botones `[M]` (maximizar/restaurar) y `[X]` (cerrar), y esquina inferior derecha para redimensionar.
- **Teclado en pantalla universal (`XTest`):** teclado inferior que no roba el foco y escribe en cualquier aplicación X11 enfocada.
- **Configuración atómica `clave=valor`:** parser en C de una sola pasada; los ajustes del usuario se guardan en `~/.config/lanix-shell/` con escritura atómica (`.tmp` → `fsync()` → `rename()`) y respaldo/recuperación automática `.bak` (pensada para cortes de energía del microUSB).
- **Modos de energía y arranque seguros (`modes.conf`):** los comandos se pasan a `argv[]` sin `/bin/sh -c`, se rechazan metacaracteres de shell (`; | & \` $ > <`), se ejecuta `sync()` antes de acciones críticas y cada acción pide **confirmación** en un diálogo con casilla *"No volver a mostrar"*.
- **Config de Xorg verificada en hardware:** `xorg/10-lanix-fbdev.conf` usa `modesetting` (`/dev/dri/card0`) + `libinput` sobre `/dev/input/event0`, con DPMS desactivado.

## Capturas

### v0.1.2

| Escritorio con botones de scroll y brillo | Teclado: letras grandes y flechas | Teclado: símbolos con barra vertical |
|---|---|---|
| ![Escritorio v0.1.2](screenshots/v012_desktop.png) | ![Teclado letras](screenshots/v012_osk_letters.png) | ![Teclado símbolos](screenshots/v012_osk_symbols.png) |

| Terminal con teclado de símbolos |
|---|
| ![Terminal y teclado](screenshots/v012_xterm_osk.png) |

### Versiones anteriores

| Menú de apps | Ventana flotante | Confirmación de modos |
|---|---|---|
| ![Menú de apps](screenshots/v011_drawer.png) | ![Ventana flotante](screenshots/v011_floating.png) | ![Confirmación](screenshots/v011_modes_confirm.png) |

## Instalación

### a) Desde el paquete `lanix-shell-v0.1.2.tar` (Debian 12 en la microSD)

Requisitos en la tablet: Debian 12 (SD) con Xorg, `xserver-xorg-video-modesetting`, `xserver-xorg-input-libinput` y `xterm`.

1. Descarga `lanix-shell-v0.1.2.tar` desde [Releases](https://github.com/spytherabbit/lanix-shell/releases/tag/v0.1.2) y verifica su SHA-256:

   ```sh
   sha256sum lanix-shell-v0.1.2.tar
   # d475ed293d604a4bb584513f4de1e660d5e14835567d2d68e59e9eacf077ef12
   ```

2. Copia el `.tar` a la tablet (por ejemplo a `/mnt/sd/` en la microSD FAT32, o a `/tmp/` por `scp`) y extráelo:

   ```sh
   mkdir -p /tmp/lanix-v012
   tar -xf /mnt/sd/lanix-shell-v0.1.2.tar -C /tmp/lanix-v012
   cd /tmp/lanix-v012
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

   > Si ya tenías una copia de usuario de una versión anterior en `/root/.config/lanix-shell/`, esa copia tiene prioridad sobre `/etc/lanix-shell/`. No hace falta reemplazarla para v0.1.2 (el brillo guardado se añade solo); si quieres partir de los archivos de esta versión:
   > ```sh
   > cp -f config/modes.conf  /root/.config/lanix-shell/modes.conf
   > cp -f config/config.conf /root/.config/lanix-shell/config.conf
   > ```

   El kernel 4.4.103 no tiene consolas virtuales (`# CONFIG_VT is not set`). `init/lanix-gui` arranca Xorg **sin VT** (`:0 vt1 -sharevts -novtswitch -keeptty`) y, solo si falta, crea el enlace `/dev/tty1 -> /dev/null` para que Xorg inicie correctamente.

### b) Compilar desde el código fuente

En la propia tablet (Debian 12 `armhf`):

```sh
apt-get install --no-install-recommends -y gcc make libc6-dev libx11-dev libxtst-dev && apt-get clean
git clone https://github.com/spytherabbit/lanix-shell.git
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

- `/etc/lanix-shell/config.conf` — opciones generales (`backlight_max`, apps predeterminadas, rutas de batería/brillo). El último brillo se guarda ahí como `brightness=<1..100>` automáticamente.
- `/etc/lanix-shell/apps.conf` — accesos extra del menú de apps.
- `/etc/lanix-shell/modes.conf` — acciones del menú `Power`.
- Copia de usuario (tiene prioridad): `~/.config/lanix-shell/`.

## ⚠️ Advertencias y errores conocidos / pendientes por corregir

- **Brillo:** el brillo real de la Lanix E7 llega al 100 % físico cerca del **50 %** del valor crudo; por eso `config.conf` trae `backlight_max=128`.
- **`lanix-lock` todavía no está incluido:** la pantalla de bloqueo y la suspensión están previstas para **v0.2**, así que por ahora el sistema arranca directo en `lanix-shell`.
- **Scroll en apps que no usan la rueda del ratón:** los botones ▲ / ▼ envían eventos de rueda; una app que ignore la rueda no se desplazará.
- **Título de ventana en la barra:** al añadir los botones de scroll, el espacio del título de la ventana activa es más corto y se recorta antes.
- **Verificado en Xvfb (1024x600), pendiente de probar en la tablet:** scroll, repetición de `Bksp`, brillo persistente y que la pantalla no se apague por inactividad.
- **Fondos animados:** no se soportan por diseño, para cuidar la batería (todo se dibuja por CPU).
- **Apps de ejemplo:** `Archivos`, `Navegador`, `Editor` y `Red` aparecen como `(no inst.)` hasta que instales esas apps (por ejemplo `pcmanfm`, `netsurf-gtk`, `nano`, `nmtui`).

## Historial

- **v0.1** — primera versión: barra superior, menú de apps, teclado `XTest`, gestor de ventanas maximizado, configuración atómica con `.bak` y modos seguros con confirmación. (Etiquetada en git, sin Release.)
- **v0.1.1** — `backlight_max`, `builtin:recovery`/`builtin:loader`, apps predeterminadas configurables, ventanas flotantes y config de Xorg `modesetting` + `libinput`.
- **v0.1.2** — botones universales de scroll ▲ / ▼ con repetición, letras grandes en el teclado, brillo persistente, auto-repetición de `Bksp` y de las flechas, flechas de 4 direcciones y tecla `|`, y pantalla siempre encendida (sin DPMS). **Versión estable en Releases.**

## Proyectos relacionados

- [lanix-e7-debian](https://github.com/spytherabbit/lanix-e7-debian) — Debian 12 para Lanix Ilium Pad E7 (SD)
- [lanix-e7-hybrid-boot](https://github.com/spytherabbit/lanix-e7-hybrid-boot) — arranque híbrido Linux/Android desde microSD
- [lanix-e7-twrp](https://github.com/spytherabbit/lanix-e7-twrp) — TWRP 8.1 para Lanix Ilium Pad E7

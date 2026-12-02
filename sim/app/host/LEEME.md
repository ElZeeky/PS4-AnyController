# Simulador de PC del Companion

Ejecuta **la misma app que va a la PS4** (`app/rebuild/main.c`, sin tocarla) en una ventana de
Windows. No hay que generar `.pkg`, instalarlo ni reiniciar la consola para ver un cambio de UI.

## Uso rápido (Windows)

```powershell
.\sim\app\host\dev.ps1                    # abre la ventana y recompila cuando se modifica el código
.\sim\app\host\dev.ps1 -Go settings       # salta directamente a ajustes
.\sim\app\host\dev.ps1 -Reset             # restaura build\sim\sandbox
.\sim\app\host\dev.ps1 -BuildOnly         # compila sin abrir la ventana
.\sim\app\host\dev.ps1 -Headless -Reset   # genera capturas PPM en build\sim\shots
```

`-Go`: `diagnostics`, `controllers`, `tester`, `support`, `settings`, `installation`.
Solo hace falta `zig` (el mismo de `.tools\zig\zig.exe`). Primera compilación ~10 s; después ~1 s.

## Controles

| Teclado | Mando PS4 | Mando Xbox (XInput) |
|---|---|---|
| Flechas | D-pad | D-pad |
| Enter / Z | Cruz | A |
| Retroceso / X | Círculo | B |
| C / V | Cuadrado / Triángulo | X / Y |
| Q / E | L1 / R1 | LB / RB |
| 1 / 3 | L2 / R2 | gatillos |
| F / G | L3 / R3 | clic de sticks |
| Tab | Options | Start |
| W A S D / I J K L | stick izq. / der. | sticks |

Salir de la app: Tab + Retroceso (igual que Options + Círculo en la PS4), o cerrar la ventana.
Un mando de PS4 solo se detecta si usas DS4Windows (emula XInput).

## Capturas sin ventana (para IA y revisiones)

```bash
bash sim/app/host/shots.sh              # captura todas las pantallas en build/sim/shots/*.png
bash sim/app/host/shots.sh mi-script    # usa sim/app/host/scripts/mi-script.txt
```

Funciona en Linux/macOS con `gcc` y `python3` + Pillow. Es la forma de que una IA **vea** el resultado.

### Lenguaje de los scripts

```
wait 20             # frames sin hacer nada
tap CROSS           # pulsa y suelta (también acordes: tap OPTIONS+CIRCLE)
hold L1 4           # mantiene L1 4 frames
stick 70 50 200 160 # sticks 0..255 (128 = centro)
trigger 120 255     # L2 y R2 analógicos
shot build/sim/shots/x.ppm
quit
```

## Qué es real y qué no

* **Real**: todo el dibujo, la navegación, el editor de ajustes, instalación/restauración,
  informe de soporte, diagnóstico. El simulador prepara `build/sim/sandbox` con datos de
  `app/tests/fixture` y un encabezado ELF sintético de 64 bytes que no se puede ejecutar.
* **Simulado**: el mando (teclado/XInput), el vídeo (ventana), el reloj, los usuarios de la consola
  (`-Players 2` o `XCP_SIM_PLAYERS=2`), la vibración y la luz (se escriben en la consola de PowerShell).
* **No existe en PC**: actualizaciones online (SceHttp), USB del payload, el comportamiento real del
  mando en la PS4. Lo que se vea bien aquí **hay que confirmarlo igualmente en la consola**.

## Cómo funciona (para quien lo mantenga)

* `host/shim/orbis/*.h` + `host_orbis.[ch]`: imitan solo las ~25 llamadas Orbis que usa `main.c`.
* `host_redirect.h` (se inyecta con `-include`) + `host_fs.c`: redirigen `/data/...` y `/app0/...` al sandbox.
* `backend_win32.c`: ventana GDI + XInput, sin dependencias. `backend_headless.c`: sin ventana, tiempo virtual.
* `sim_stubs.c`: sustituye `update_net.c` (necesita SceHttp/SceSsl).
* Si añades una llamada `sce*` nueva a la app, añade su versión falsa en `host_orbis.[ch]`.

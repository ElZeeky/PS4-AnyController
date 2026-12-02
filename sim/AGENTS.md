# AGENTS.md — instrucciones para cualquier IA que trabaje en este repositorio

Léelo entero antes de tocar nada. Después lee `PROGRESS.md` (memoria compartida entre sesiones),
`PLAN.md`, `TASKS.md` e `ISSUES.md`. El usuario habla español; responde en español.

## Qué app es la que se instala

La app real del PS4 es **`app/rebuild/`** (1280×720, `main.c` + `editor.c` + `install.c` …), compilada con
`app/rebuild/build.ps1`. `app/src/` aporta el renderizador (`gfx.c`, `theme.h`, `font_data.h`). Las pantallas de
`app/screens/` y `app/src/ui.c` (1920×1080) son un intento anterior: **no se instalan**, no las uses salvo
que el usuario lo pida.

## Cómo trabajar sin pararte a mitad (importante)

El usuario se queja de que la IA "se para muy rápido". Para evitarlo:

1. **Trabaja en bucle hasta cumplir los criterios de aceptación**, no hasta "tener una primera versión".
   No termines el turno con "si quieres, continúo". Termina solo cuando la lista de `UI-PLAN.md` esté
   completa o haya un bloqueo real que solo el usuario pueda resolver (p. ej. probar en la consola).
2. **Cada cambio de UI se verifica viéndolo**: `./app/host/shots.sh` genera PNG en `build/sim/shots/`; ábrelos
   (mira la imagen) y compara con el criterio. No des una pantalla por buena sin haberla mirado.
3. **Trabaja por hitos pequeños y cerrados**: un hito = una pantalla o un componente, con captura antes/después.
   Al cerrar cada hito: marca la casilla en `UI-PLAN.md` y añade 2–3 líneas a `PROGRESS.md`. Así, si la
   sesión se corta, la siguiente continúa donde quedó.
4. Si una orden falla, **arréglala y reintenta**; no abandones la tarea por un error de compilación.
5. Si la conversación se hace larga, guarda el estado en `PROGRESS.md` antes de resumir/compactar.
6. No hagas preguntas que puedas resolver leyendo el código o mirando una captura. Pregunta solo
   decisiones de producto (nombres, marca) o cosas que exijan hardware.

## Herramientas de verificación (todas existentes)

| Para qué | Comando |
|---|---|
| Ver todas las pantallas (Linux/macOS/WSL) | `./app/host/shots.sh` |
| Ventana interactiva con recarga (Windows) | `.\app\host\dev.ps1 [-Go pantalla]` |
| Tests del núcleo | build de `tests/run_tests.c` (ver `README.md`, `PROGRESS.md`) |
| Compilar para PS4 (necesita OpenOrbis + zig) | `app/rebuild/build.ps1` |

Si añades una llamada `sce*` a `app/rebuild/*.c`, implementa su versión falsa en `app/host/host_orbis.[ch]`;
si no, el simulador deja de compilar. Detalles en `app/host/LEEME.md`.

## Reglas de diseño de la UI (resumen; el detalle está en `UI-PLAN.md`)

* **Pensada para mando**: toda acción alcanzable con D-pad/stick + Cruz/Círculo/L1/R1. Cada pantalla muestra
  siempre una barra de ayuda con los botones **reales** (glifos de `app/rebuild/button_glyphs.h`, no texto).
* **Una sola plantilla de pantalla**: cabecera, título, contenido, barra de ayuda inferior. Mismos márgenes
  (56 px), mismas tipografías (`F_TITLE` títulos, `F_CARD` subtítulos, `F_BODY` texto, `F_SMALL` secundario).
* **Colores solo de `app/src/theme.h`**; el color transmite significado (OK verde, aviso ámbar, error rojo).
* Nada de texto cortado ni solapado a 1280×720 (zona segura de TV: 5 % de margen).
* Foco siempre visible; Círculo siempre vuelve atrás; sin acciones destructivas sin confirmación.

## Límites (no los cruces sin pedirlo)

* No cambies el protocolo del payload, el formato de `AnyController.ini`, `.status` ni la verificación de
  actualizaciones firmadas. La UI solo presenta y edita lo que ya existe.
* No declares "probado en consola" nada que solo se haya visto en el simulador. Escríbelo en `ISSUES.md`
  como "pendiente de verificar en PS4".
* No toques `third_party/`, `release/` ni binarios (`*.pkg`, `*.elf`, `eboot.bin`) salvo para regenerarlos
  con los scripts oficiales.
* No inventes resultados: si no pudiste compilar o ejecutar algo, dilo.

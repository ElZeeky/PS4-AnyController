# Plan de rediseño de la UI del Companion

Estado: **las doce vistas de Figma tienen implementación en la Companion nativa**. El plan original al final de este archivo sirve de referencia para el trabajo de acabado.
El archivo [PS4-ANYCONTROLLER](https://www.figma.com/design/hEctXQrGvjvAxLXMexSzbH/PS4-ANYCONTROLLER?node-id=7-198) define la composición vigente a 1280 × 720.

| Vistas | Capturas del simulador en `build/sim/shots/` |
| --- | --- |
| Diagnóstico, conexión, integridad, USB y sesiones de usuario | `01` a `05` |
| Inicio del tester, entrada en vivo y reinicio de rangos | `06`, `07`, `07b` |
| Portada de soporte, revisión y guardado | `08`, `09`, `09b` |
| Ajustes y remapeo | `10`, `10b` |
| Instalación, restauración, confirmación y salida | `11`, `11b`, `12`, `13` |

- [x] Cabecera compacta, cinco pestañas, ayudas a 64 px del borde, foco visible y cuatro glifos originales exportados del diseño.
- [x] Diagnóstico con L1/R1 entre las cuatro vistas y resultados derivados de los datos recibidos.
- [x] Tester con barras analógicas, mapa digital y pulsación mantenida de Círculo y Cuadrado para volver y reiniciar rangos.
- [x] Ajustes con filas alineadas, estado de cambios pendientes y rango de los dos ajustes numéricos.
- [x] Instalación con selección horizontal y confirmación. Options abre un diálogo de salida desde las portadas.
- [x] Diecisiete capturas del simulador, exportación local de un informe y paquete de desarrollo validado por PkgTool.
- [ ] Prueba en PS4 11.00. Confirmar legibilidad en TV, mandos reales, salida al menú y comportamiento de instalación, AutoRun y actualizaciones.

La app conserva el flujo real de ajustes, recuperación y comprobación de actualizaciones. Los números de orden del tablero se omiten en la interfaz. El simulador Windows se verificó con el compilador LLVM. El archivo autogenerado `app/rebuild/ui_glyphs.h` identifica los nodos originales de los cuatro glifos.

## Plan anterior a Figma

Los criterios que piden otra composición, una cuadrícula de accesos o un simulador de componentes específico describen el diseño anterior. Para el recorrido vigente, ejecutar `bash sim/app/host/shots.sh` o `.\sim\app\host\dev.ps1 -Headless`.

## Problemas detectados (vistos en las capturas del simulador, 1280×720)

1. Las subpantallas repiten la cabecera grande (logo + "AnyController") y el título queda pegado debajo de la línea.
2. Cada pantalla coloca los elementos a mano con coordenadas distintas: márgenes, tamaños y alineaciones incoherentes.
3. La ayuda de botones es texto plano (`Circle   Back`) con tamaños distintos según la pantalla; no usa los glifos.
4. Inicio: un menú de 5 filas y una tarjeta enorme que solo repite una descripción; mucho espacio vacío y poca información.
5. Tester: sticks pequeños, hilera de 15 botones diminuta, título/estado/ayuda sin jerarquía.
6. Diagnóstico → Transporte: caja grande casi vacía con texto pequeño; Integridad: hashes en texto corrido sin formato.
7. Ajustes: valores desalineados (`15`, `Off` a distinta altura), sin indicar qué fila es editable ni el rango.
8. Instalación: un solo bloque de texto; las acciones (Instalar/Restaurar/AutoRun) no parecen botones.
9. Salir con Options+Círculo no es descubrible; no hay una forma visible de volver atrás en el inicio.
10. Nada indica claramente el estado general (payload instalado / en marcha / mando detectado) de un vistazo.

## Hito 1 — Sistema de componentes (hacerlo primero; todo lo demás lo usa)

Crear `app/rebuild/ui_kit.c/.h` (compilable en PS4 y en el simulador; añadirlo a `build.ps1`, `dev.ps1`, `build_sim.sh`):

- [ ] `ui_screen_begin(t, titulo, subtitulo)`: cabecera compacta (logo pequeño + migas) y título coherentes.
- [ ] `ui_help_bar(t, items[])`: barra inferior fija con glifo + etiqueta (`CROSS "Seleccionar"`, `CIRCLE "Atrás"`…).
- [ ] `ui_card`, `ui_row(label, value, tono)`, `ui_badge(estado)`, `ui_button(label, glifo, foco)`.
- [ ] `ui_list` con foco, scroll y flechas de "hay más"; `ui_stick_view`, `ui_bar` (gatillos), `ui_toast`.
- [ ] Una página de demostración en el simulador (`dev.ps1 -Go kit`) con todos los componentes y estados.

## Hito 2 — Pantallas (una por una, con captura antes/después)

- [ ] **Inicio**: panel de estado (mando, payload, versión, última señal) + 5 accesos en cuadrícula con icono; sin tarjeta de relleno.
- [ ] **Controles / tester**: sticks grandes con valor numérico, barras de L2/R2, mapa de botones legible, "visto" persistente.
- [ ] **Diagnóstico**: 4 pestañas (L1/R1 cambian pestaña) en lugar de ciclar con Cuadrado; resultado por colores (OK/aviso/error).
- [ ] **Soporte**: lista de lo que incluye el informe, botón claro "Guardar informe", ruta del archivo copiable.
- [ ] **Ajustes**: filas alineadas, valor + rango, foco visible, indicador de cambios sin guardar, "Guardar/Descartar" siempre visibles.
- [ ] **Instalación**: estado actual + 3 botones (Instalar / Restaurar / AutoRun) con confirmación en diálogo modal.

## Hito 3 — Manejo con mando

- [ ] Navegación coherente en todas las pantallas (arriba/abajo = filas, L1/R1 = pestañas/secciones, Cruz = aceptar, Círculo = atrás).
- [ ] Repetición al mantener pulsado y tolerancia al stick (ya hay `nav_step`; reutilizar, no duplicar).
- [ ] Alternativa a Options+Círculo para salir: entrada "Salir" en el Inicio y diálogo de confirmación.
- [ ] Tamaños de texto legibles a 3 m en una TV (mínimo `F_BODY` para todo lo que se lea; `F_SMALL` solo secundario).
- [ ] Sin trampas: ninguna pantalla sin ayuda visible; ningún callejón sin salida con el mando.

## Hito 4 — Acabado y paso a PS4

- [ ] Transiciones/foco sutiles (sin coste de CPU alto; el renderizador es por software).
- [ ] Revisar zona segura TV (5 %) y contraste (texto ≥ 4.5:1 sobre su fondo).
- [ ] `build.ps1` → `.pkg` de desarrollo; checklist de prueba en consola (todas las pantallas, mando USB, mando Bluetooth).
- [ ] Anotar en `ISSUES.md` lo que solo se pudo ver en el simulador y falta confirmar en la PS4.

## Criterio de "terminado"

Todas las casillas marcadas, `./app/host/shots.sh` sin texto cortado/solapado en ninguna captura, el simulador compila
con `dev.ps1`, y `app/rebuild/build.ps1` genera el `.pkg` sin errores.

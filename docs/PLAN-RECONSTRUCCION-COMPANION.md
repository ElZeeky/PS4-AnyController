# Plan de reconstrucción de AnyController Companion

**Objetivo.** Reconstruir la Companion y ampliar AnyController tomando OneFamily como referencia funcional completa. El inventario incluye aplicación guiada, daemon, prueba y remapeo de mandos, perfiles por dispositivo, calibración, configuración, AutoRun, actualizaciones, compatibilidad de mandos y las funciones de salida que OneFamily documenta. Cada función se incorporará al componente que corresponda, Companion o payload, y se comprobará en hardware antes de anunciarla como compatible. Se revisarán las licencias y atribuciones al reutilizar código de OneFamily.

**Plataforma de prueba disponible.** PS4 con firmware 11.00 y GoldHEN 2.4b18.10 o posterior. **Objetivo de compatibilidad.** Investigar compatibilidad desde los firmwares antiguos hasta 14.02, atendiendo diferencias de API, GoldHEN y offsets. 11.00 es la única consola disponible para validar directamente, no el límite del objetivo. La matriz no presentará compilaciones ni inferencias como pruebas físicas.

**Interfaz.** Inglés en toda la aplicación.

**Mandos disponibles para prueba directa.** DualShock 3, DualShock 4 y Manba en firmware 11.00. Para otros modelos se investigarán logs compartidos por testers y fuentes públicas, señalando la procedencia y nivel de evidencia.

**AutoRun.** Opción del asistente con explicación y confirmación. AutoRun es la lista de GoldHEN que carga automáticamente un payload al iniciar GoldHEN/PS4. Si se omite, se puede arrancar manualmente desde LaunchPad.

## Lectura de los registros

El registro actual `build/companion-rebuild/logs/AnyController.rebuild.log` confirma que la prueba nativa de fase 1 se ejecuta correctamente en la consola:

- Vídeo abierto, memoria asignada y mapeada, dos búferes registrados.
- User Service y Pad inicializados. `scePadOpen` devolvió un handle válido y `scePadReadState` detectó un mando conectado.
- Se envió el primer fotograma.
- El modo de prueba se activó y desactivó tres veces.
- La aplicación terminó con código cero.

Los dos registros de la Companion anterior son idénticos. Su secuencia confirma que la aplicación antigua también abría vídeo y mando, instalaba y verificaba un payload de 352.088 bytes, y luego emitía tres avisos de discrepancia con el manifiesto. No muestra qué valores originaron esos avisos. La versión de fase 2 registra el arranque y la prueba de mando, pero no registra todavía la apertura ni los resultados de su pantalla diagnóstica. Por tanto, la fase 1 queda verificada en consola y la fase 2 queda pendiente de una comprobación explícita de interfaz y de comparación de hashes.

## Dirección de producto

La app debe llevar al usuario desde el primer arranque hasta un mando funcionando, con el estado real del payload a la vista. La pantalla de inicio debe ofrecer una acción principal clara según el estado detectado. Cada operación de escritura debe explicar qué archivo afectará, pedir confirmación cuando cambie AutoRun o sustituya el payload, comprobar el resultado leyendo de nuevo y conservar una vía de recuperación.

La navegación tendrá secciones accesibles desde el mando, foco visible a distancia de televisión, controles repetibles con cruceta o stick, mensajes de estado y salida coherente desde todas las pantallas. La prueba de mando tendrá modo aislado para no navegar por accidente mientras se mueven sticks o botones. Se toma esta interacción de OneFamily como referencia funcional.

## Fases de implementación

Las fases son de construcción interna. La validación de uso se entregará en un único paquete candidato cuando todas estén terminadas. No hace falta que el usuario instale una versión por fase. Se mantiene un paquete técnico de diagnóstico sólo si ayuda a resolver un fallo concreto de consola.

### 0. Investigar OneFamily y cerrar arquitectura/contratos

1. Hacer una matriz de paridad con todas las funciones publicadas de OneFamily: daemon USB/Bluetooth, XInput, HID genérico, Switch Pro, Xbox, Stadia, DS3, DualSense/Edge, emulación DS4, varios usuarios/jugadores, rumble, gyro, batería, touchpad, audio, LEDs, triggers adaptativos, hotplug, prueba, calibración, remapeo, perfiles, configuración, AutoRun, logs, estado, instalación y actualizaciones.
2. Auditar las implementaciones del repositorio OneFamily. Separar código existente de afirmaciones documentales, revisar dependencias y técnicas de kernel, y preservar avisos de licencia MIT al portar.
3. Contrastar cada función con AnyController: descriptores/reportes, decoder HID, `sceUsbd`, API virtual `libScePad`, Bluetooth, perfiles de usuario, salida a mandos y diferencias de firmware hasta 14.02.
4. Auditar lo ya presente en el payload, `settings.c`, `model.c` y la Companion, indicando qué se conserva, reescribe, porta o amplía.
5. Crear matriz Firmware × GoldHEN × controlador × conexión × función. Registrar pruebas propias, logs aportados, documentación pública y pruebas host por separado. Buscar evidencia para firmwares intermedios y 14.02.
6. Definir estados, contratos de archivos, heartbeat, límites, mensajes y arquitectura versionada para Companion, daemon, perfiles y almacenamiento por firmware.
7. Mantener el código y PKG actuales durante la migración.

**Aceptación.** Cada estado tiene una fuente de verdad y una respuesta visible. El paquete de reconstrucción se distingue claramente en XMB hasta que se confirme el paquete final.

**Entrega interna.** Matriz de paridad, compatibilidad firmware/API/controlador y evidencia, más el mapa de módulos a portar o desarrollar.

### 1. Base de ejecución y navegación

1. Conservar el arranque de vídeo, registro de búferes, lectura de `scePad` y limpieza que ya han funcionado en firmware 11.00.
2. Incorporar un ciclo de aplicación con secciones, navegación consistente, foco visible y control de repetición de botones.
3. Añadir recuperación de desconexión del DualShock 4 y errores de `scePadReadState`, sin bloquear el renderizado.
4. Mantener la prueba aislada con botones, cuatro ejes analógicos, triggers, D-pad, botón PS y estado de conexión.
5. Añadir un registro con versión de app, firmware, resultados de inicialización, cambios de pantalla y errores. Evitar escribir el mismo evento cada fotograma.
6. Probar frames, salida por botones, desconexión/reconexión y navegación en el host y en PS4 11.00.

**Aceptación.** La app arranca repetidamente, responde a entradas rápidas, no deja la pantalla congelada y se puede cerrar de forma controlada.

### 2. Diagnóstico fiable del payload

1. Leer el ELF instalado, `/data/AnyController.installed`, `/data/AnyController.status`, configuración, AutoRun y logs sin asumir que todos existen.
2. Comparar tamaño y SHA-256 del ELF con el manifiesto. Mostrar esperado, observado y el resultado exacto, incluidos manifiesto ausente, incompleto, ELF demasiado grande y error de lectura.
3. Mostrar por separado la versión anotada al instalar, la versión/build del heartbeat reciente y el estado de antigüedad del heartbeat. No llamar «en ejecución» a una versión inferida de un heartbeat obsoleto.
4. Explicar discrepancias como casos separados. Un ELF modificado con tamaño igual, un manifiesto antiguo, una instalación externa y una versión nueva del payload no deben producir el mismo mensaje.
5. Mostrar configuración guardada frente a revisión que adoptó el daemon. Enseñar el error del parser cuando el estado sea inválido.
6. Incluir visor de log con desplazamiento, límite de lectura, actualización manual y errores de archivo visibles.
7. Guardar en el log eventos de apertura de la pantalla, origen de cada dato y veredicto, omitiendo hashes completos si ensucian el registro principal.

**Aceptación.** Una modificación de un byte, un manifiesto con tamaño incorrecto, un manifiesto ausente, un heartbeat viejo y una configuración inválida se distinguen de forma verificable.

### 3. Instalación, actualización local y recuperación

1. Comprobar el payload incluido en `/app0` antes de tocar el instalado. Validar longitud, cabecera ELF de 64 bits, tamaño permitido y versión esperada.
2. Escribir a un temporal único, cerrar, leer de nuevo y verificar tamaño y SHA-256.
3. Crear/verificar la copia de seguridad. Si no se puede crear una copia requerida, detenerse y explicar el error.
4. Sustituir el archivo de forma recuperable. En la PS4 no depender de que `rename` sustituya un destino existente. Diseñar el orden temporal, backup y restauración para cada fallo parcial.
5. Leer de nuevo el destino final. Sólo entonces escribir el manifiesto temporal y confirmarlo. Ante cualquier fallo, restaurar la copia previa y volver a verificarla.
6. Implementar restauración de backup con las mismas comprobaciones. No declarar éxito si falla la copia o la verificación.
7. Separar instalar el payload incluido, restaurar copia, instalar actualización y arrancar AutoRun en etiquetas y confirmaciones.

**Aceptación.** Simulaciones de disco lleno, copia parcial, `rename` fallido, backup ilegible y reinicio entre pasos nunca terminan con un éxito falso ni una pérdida silenciosa del payload anterior.

### 4. AutoRun de GoldHEN sin alterar otras entradas

1. Entender y preservar la estructura real de `payloads.ini`, incluidas secciones, comentarios, espacios, CRLF, líneas no relacionadas y entradas desconocidas.
2. Añadir/quitar únicamente la entrada canónica de AnyController, detectando duplicados y variantes de ruta de forma segura.
3. Guardar una copia previa verificada antes del cambio.
4. Escribir temporal, verificarlo y reemplazar de forma recuperable.
5. Confirmar con una lectura completa que se activó/desactivó sólo AnyController.
6. Si el formato no se entiende o el archivo excede el límite, no modificarlo y dar una explicación y salida de recuperación.

**Aceptación.** Un fixture con varios payloads conserva cada línea ajena al alternar AnyController. El caso de un INI vacío, sin salto final y con CRLF también funciona.

### 5. Configuración integrada y perfiles

1. Reutilizar el parser y serializador compartidos `core/src/settings.c` como base, versionando el esquema y manteniendo migración de archivos existentes.
2. Crear editor visual de botones HID con captura de entrada, asignación a acciones PS4, vista de prueba aislada y guardar/cancelar. Añadir swaps L1/R1 y L2/R2, orientación de botones Switch, mapeos Guide/Back/View y combinaciones PS/touchpad configurables.
3. Validar valores antes de guardar, ofrecer guardar/descartar/restablecer y proteger cambios sin guardar al cambiar de pantalla.
4. Implementar perfiles por VID/PID, detección del dispositivo activo, crear/renombrar/restablecer perfil y aplicar en conexión. El payload selecciona perfil al abrir el dispositivo y vuelve a cargar al hacer hotplug.
5. Añadir calibración de centros y deadzones midiendo el mando en reposo y el recorrido completo, con muestras visibles, cancelar, guardar/deshacer y límites. La prueba incluirá sticks, triggers, botones y hat/D-pad.
6. Guardar en temporal, comprobar lectura byte por byte y mostrar si el daemon adoptó la revisión nueva.
7. Añadir paneles específicos DualSense/Edge y Switch Pro sólo cuando las capacidades respectivas de transporte, datos y salida estén implementadas en el daemon.

**Aceptación.** Perfiles se aplican al dispositivo correcto tras conectar, desconectar y reiniciar. Ajustes válidos sobreviven reinicios, valores fuera de rango no se escriben y formatos anteriores se migran sin perder valores.

### 6. Daemon y paridad de funciones de mando

1. Separar la Companion gráfica del daemon residente que mantiene lectura de dispositivos y crea los mandos virtuales. Definir estado común mediante archivos versionados y heartbeat.
2. Portar/adaptar soporte de USB XInput y perfiles conocidos, USB HID dinámico, hotplug y asignación de jugador. Mejorar la enumeración de endpoints, descriptores, timeouts y limpieza de recursos.
3. Añadir mapeo visual para HID y perfiles persistentes. Completar casos de control que falten en AnyController y tests de reportes/descriptores.
4. Investigar y desarrollar rumble, gyro, batería, touchpad/coordinates, mic y LEDs según soporte real del dispositivo y APIs de salida de PS4. La salida de vibración o sensores requiere transporte bidireccional, gestión de reportes y soporte correspondiente en el formato virtual.
5. Investigar USB/Bluetooth DualSense/Edge, DS3 y multi-mando. Auditar métodos de integración de OneFamily por firmware, detectar versiones de forma segura, cubrir errores de patrón y desactivar únicamente la función no soportada.
6. Añadir combinaciones para PS/touchpad, control de perfiles de usuario y selección de jugador. Evitar que combos disparen acciones de navegación mientras el modo de prueba está activo.
7. Medir frecuencia de lectura, latencia, pérdida de reports y uso de CPU con dispositivos representativos. Comparar objetivos de 250 Hz/4 ms con límites observados, sin imponer polling ocupado a la interfaz.
8. Documentar firmware probado y estado de cada controlador como confirmado, parcial, no probado o no soportado con evidencia asociada.

**Aceptación.** Cada capacidad publicada tiene captura/log o prueba reproducible por firmware y dispositivo. El fallo de una característica opcional no bloquea USB estándar ni causa congelación o kernel panic.

### 7. Actualizaciones de payload y de la Companion

1. Leer releases con un parser JSON real o un parser acotado y probado. No extraer URLs/versiones buscando subcadenas sin atender al objeto del asset.
2. Exigir TLS con verificación de certificados. No aceptar cualquier certificado. Si el almacén de CA de la consola no está disponible, documentar e implementar una verificación autenticada adecuada al entorno antes de habilitar instalación en línea.
3. Vincular el asset ELF con su hash esperado autenticado, por ejemplo un manifiesto firmado o un hash cuyo origen se valide. Calcular el hash local y compararlo antes de instalar.
4. Limitar tamaño de respuesta/descarga, controlar redirecciones y dominio, gestionar HTTP no exitoso, timeout, desconexión y cancelación.
5. Descargar a temporal, verificar firma/hash, ELF y versión. Reutilizar el instalador transaccional de la fase 3.
6. Diferenciar actualización del payload y actualización del PKG de Companion. No informar que la Companion se actualiza sola si requiere Package Installer.
7. Mostrar versión instalada, candidata, notas, tamaño, progreso, resultado y procedimiento para reiniciar el payload.

**Aceptación.** Una respuesta malformada, certificado no confiable, URL fuera del dominio esperado, descarga truncada, ELF inválido o hash incorrecto se rechazan antes de reemplazar archivos.

### 8. Interfaz final y flujo de primer uso

1. Diseñar Inicio con estado y acción recomendada: instalar, iniciar/activar AutoRun, revisar configuración o abrir diagnóstico.
2. Crear secciones de mandos, configuración, payload, sistema/archivos, actualizaciones e información según funciones existentes y verificadas.
3. Tomar de OneFamily el enfoque de instalación guiada, prueba de botones, estado del sistema y configuración legible. Ajustar nombres y pantallas a las capacidades de AnyController.
4. Usar textos breves en inglés, controles de televisión, selección con cruceta, ayudas contextuales y mensajes que sobrevivan el tiempo suficiente para leerse.
5. Añadir un recorrido inicial que detecte prerrequisitos, estado del payload, backup, configuración y opción AutoRun. No efectuar escrituras sin confirmación clara.
6. Revisar contraste, tamaños desde sofá, foco, texto recortado, idioma y comportamiento con resoluciones soportadas.

**Aceptación.** Una persona puede instalar y verificar el payload usando la app y la pantalla describe el paso siguiente sin consultar documentación externa.

### 9. Verificación integral y entrega de un único candidato

1. Compilar con warnings visibles, validar ELF/SELF/PKG y generar un informe con hash del paquete, versión y contenido.
2. Ejecutar pruebas portables de parser, SHA-256, estado, actualización de INI, recuperación e instalador mediante backend de archivos simulado.
3. Usar fixtures copiados de estructuras de archivos plausibles y fixtures adversos. No usar rutas reales de consola en las pruebas host.
4. Revisar cada pantalla en preview host y comprobar interacciones con secuencias de botones.
5. Realizar una única ronda de validación manual consolidada en PS4 11.00. Comprobar arranque limpio, primera instalación, mandos, perfiles, ajustes, calibración, reinicio, AutoRun, discrepancia/hash, rollback y actualizaciones si hay red.
6. Hacer pruebas de fallos controlados en directorios temporales host antes de cualquier escritura destructiva en consola.
7. Publicar un solo PKG candidato, instrucciones breves de instalación y checklist de la ronda. Mantener el log de consola con ID de compilación para asociar evidencias.

**Aceptación final.** Toda la paridad acordada pasa pruebas host; el PKG y daemon se instalan/ejecutan en PS4 11.00; la matriz documenta el alcance real en cada firmware; la ronda consolidada no pierde la copia anterior ante fallos; el diagnóstico explica discrepancias y las funciones de mando se prueban con dispositivos disponibles.

## Lista de problemas heredados que deben quedar resueltos

- El mensaje de integridad de la app antigua no muestra tamaño esperado/real ni hashes, pese a ser la anomalía repetida en el log.
- La rutina de desactivar AutoRun tiene un filtro invertido y puede conservar AnyController mientras descarta líneas de otros payloads.
- Las rutinas de instalación/actualización borran el destino activo antes de colocar el nuevo y no siempre comprueban el backup antes de depender de él.
- La actualización en línea acepta certificados sin verificación de identidad y sólo calcula un hash local, sin compararlo con uno confiable publicado.
- La Companion antigua registra una apertura de pad, pero su interfaz y lectura pueden no representar correctamente el estado de conexión tras desconectar/reconectar.
- Los dos logs antiguos aportados son copias idénticas, no evidencia de dos ejecuciones distintas.

## Decisiones confirmadas y pendientes

- **Prueba directa inicial.** PS4 11.00 con GoldHEN 2.4b18.10 o posterior.
- **Compatibilidad objetivo.** Investigar firmwares hasta 14.02. La matriz indicará cuáles se probaron en consola y cuáles se basan en logs/documentación.
- **Mandos disponibles.** DualShock 3, DualShock 4 y Manba para pruebas directas. Para el resto se usarán logs de testers e investigación pública, sin marcarlos como pruebas propias.
- **Idioma.** Inglés en toda la UI y textos de instalación.
- **Alcance.** Incorporar la paridad funcional documentada de OneFamily y mejorarla. Esto amplía también el daemon/payload.
- **Perfiles.** Se añadirán perfiles por mando. Diseño provisional: /data/AnyController/controllers/<VID>_<PID>.ini, migrando la configuración global actual. Ajustes globales de la app irán aparte.
- **AutoRun.** Se ofrecerá en el asistente con explicación y confirmación, y se podrá cambiar después. AutoRun es la lista de GoldHEN que inicia payloads automáticamente al arrancar. Si se omite, AnyController se inicia manualmente desde LaunchPad.
## Estado actual y siguiente ejecución

**Candidato integrado de desarrollo.** La Companion y el ELF se empaquetan juntos. Installation permite instalar el ELF local, verificar su SHA-256 y recuperar el archivo anterior. La instalación se confirma con Cross y el cambio entra en vigor al volver a iniciar el payload. El instalador conserva una copia anterior y pide archivarla antes de reemplazarla con otra actualización.

**Entrada y perfiles.** Los modos Xbox preservan L3 y R3 por defecto. El ajuste opcional L3 + R3 touchpad click recupera el atajo. Los perfiles activados expresamente se aplican al conectar el VID/PID correspondiente y se releen junto a los ajustes globales. Los perfiles manuales anteriores se pueden cargar desde la Companion. La identificación sigue el par VID/PID que comunica el payload. Dos mandos que anuncian el mismo par comparten preajuste.

**AutoRun y diagnóstico.** Installation permite alternar AutoRun con confirmación, copia previa y comprobación posterior. Inicio muestra si hay un ELF instalado y si hay un estado reciente del payload. Diagnostics presenta el último VID/PID, contador de informes y estado de pad virtual. La Companion vuelve a abrir el mando de menú tras un error de lectura.

**Ajustes de mandos.** Los swaps L1/R1 y L2/R2 están en ajustes globales o en el perfil del dispositivo. El swap de gatillos mueve tanto los botones digitales como el valor de presión.

**Actualizaciones.** La herramienta de PC descarga el asset oficial por HTTPS y exige el tamaño y el digest de GitHub. La instalación en consola sigue el flujo de Package Installer para el PKG. La actualización directa desde la consola requiere una cadena de confianza TLS verificada en el entorno.

**Validación pendiente.** La [prueba integrada](PRUEBA-INTEGRADA-COMPANION.md) reúne instalación, restauración, AutoRun, recarga de perfiles y regreso al menú. Bluetooth, varios jugadores, remapeo HID completo y funciones de salida del mando quedan abiertos. La compatibilidad deberá confirmarse por firmware y por mando.

**Avance de la reconstrucción en desarrollo.** El menú en inglés permite abrir diagnóstico, comprobar botones y ejes, exportar soporte y editar cuatro ajustes de entrada. El editor usa el parser del payload, conserva el contenido previo del INI, prepara una copia recuperable al reemplazarlo y permite comparar la revisión guardada con el último estado comunicado. La medición en reposo propone una zona muerta para el mando que navega por la aplicación. El usuario revisa el valor antes de aplicarlo.

Los preajustes se guardan y cargan manualmente por el último VID/PID comunicado. Queda pendiente la selección automática por dispositivo y modo en el daemon. El paquete de soporte incluye los recorridos observados de ejes y gatillos, botones observados, últimos eventos de la Companion y un resumen ordenado de mensajes USB reconocidos en los últimos 64 KiB del log existente. Falta instrumentar Bluetooth y medir el comportamiento en la consola. Las fases enumeradas abajo conservan su estado histórico de prueba.

El análisis de logs y quejas comunitarias, con casos de regresión priorizados, está en [`ANALISIS-QUEJAS-COMUNIDAD.md`](ANALISIS-QUEJAS-COMUNIDAD.md). Sus criterios de diagnóstico por etapa, reconexión acotada y pruebas de mapeo forman parte de las fases 1, 2 y 6.

- Fase 1: verificada en consola PS4 11.00 mediante el registro nuevo, que contiene tres activaciones/desactivaciones del comprobador y salida limpia.
- Fase 2: el PKG está construido; la prueba en consola de la pantalla diagnóstica aún no consta en los logs.
- Las fases 2–9 están pendientes de implementación. El alcance incluye paridad funcional de OneFamily, cambios del daemon/payload, compatibilidad investigada hasta 14.02, inglés, perfiles y pruebas directas DS3/DS4/Manba en 11.00.
- Este documento sólo planifica. No modifica código, no cambia los paquetes existentes y no activa opciones de la consola.

## Requisitos incorporados de Reddit y GitHub Issues

Se ha revisado de nuevo el post de lanzamiento de r/PS4Mods —ya estaba entre las fuentes del análisis— y el tracker de GitHub. El desglose de evidencias está en [`ANALISIS-QUEJAS-COMUNIDAD.md`](ANALISIS-QUEJAS-COMUNIDAD.md). Estos puntos son parte del alcance de implementación y de la ronda única de prueba consolidada; no se consideran una fase separada que el usuario tenga que probar por entregas.

| Fuente/caso | Incorporación al plan | Fase y aceptación concreta |
|---|---|---|
| Reddit: soporte en firmwares superiores; interés en 13.02, 13.50/13.52 y petición de 14.00 | Mantener objetivo 14.02, pero investigar por firmware las APIs, GoldHEN, offsets y métodos de jailbreak. Separar “payload compila”, “payload carga” y “mando funciona”. | Fases 0, 6 y 9. La matriz documenta cada firmware como probado directamente, probado por terceros, inferido o no probado. No afirmar “compatible con todos” sólo porque el payload se carga en 11.00. |
| Reddit: la Companion requiere un DS4 para arrancar GoldHEN | Incluirlo en prerrequisitos y onboarding: un mando compatible no sustituye automáticamente al DS4 durante el arranque si GoldHEN aún no está activo. Verificar qué cambia realmente con AutoRun. | Fases 4 y 8. El asistente explica prerrequisitos y ofrece AutoRun con confirmación, sin afirmar arranque autónomo si la cadena de inicio requiere mando oficial. |
| Reddit/#5: L3+R3 usado como click de touchpad impide una acción de God of War | El click de touchpad por combo pasa a ser opcional y configurable, con desactivación clara y detección de conflictos. El comportamiento base preserva L3 y R3 individuales. La prueba debe confirmar que el juego recibe las dos pulsaciones aunque ocurran juntas. | Fases 5, 6 y 9. Comprobar combinación y pulsaciones independientes en modo prueba y juego; no activar por defecto un atajo que robe botones de juego. |
| Reddit: solicitud de elegir usuario como DualShock oficial; GitHub #4 informa Player 1 fijo y solicita varios mandos | Resolver explícitamente la contradicción entre la promesa del post de lanzamiento de selección nativa y el issue posterior. Implementar/verificar la pantalla nativa y guardar el índice que el sistema asigna. Analizar el número de dispositivos virtuales concurrentes y límites por firmware. | Fases 0 y 6. Aceptación: conectar el pad abre/asocia el selector esperado, el usuario puede elegir perfil y el mapeo no cambia por conectar un DS4 adicional. Para multi-mando, probar al menos dos mandos no oficiales a la vez y distinguir soporte no implementado de limitación técnica. |
| GitHub #3: Switch Pro + 8BitDo Wireless USB Adapter 1, permutación de tres botones faciales en FW 12.02 | Añadir identidad del adaptador y modo a perfiles/registros. Probar orientación por posición, no inferir sólo por nombre comercial. Recuperar y analizar el log adjunto como artefacto de diagnóstico. | Fases 2, 5, 6 y 9. Cada botón del Switch Pro debe producir exclusivamente la acción PS4 asociada; incluir layout Nintendo/PS4 seleccionable y cubrir el caso exacto del issue. |
| GitHub #3: latencia que quizá coincida con DS4 y Switch Pro asignados a Player 1 | No adjudicar el retraso a USB inalámbrico sin aislar variables. Añadir comparación DS4 solo, Switch Pro solo y ambos conectados; medir retraso de reportes y respuesta virtual. | Fases 6 y 9. El informe separa observación subjetiva de medición y registra condiciones de conexión/asignación. |
| GitHub #2: mando Xbox 360 inalámbrico conectado por Play & Charge | La interfaz de diagnóstico y ayuda distinguirán cable de carga Play & Charge de un enlace USB de datos y del receptor inalámbrico Xbox 360. Soporte del receptor queda como capacidad que se debe validar por separado. | Fases 2, 6 y 8. Si no se enumera ningún dispositivo de datos, informar que el cable sólo carga y sugerir receptor USB compatible; no presentar el caso como un mando “detectado pero incompatible”. |
| GitHub #1 y Reddit: preguntas sobre modelos compatibles; Xbox Series X/S “debería funcionar” pero sin prueba completa | Publicar matriz basada en evidencias, con firmware, GoldHEN, versión, VID/PID, modo, conexión y fuente. Permitir exportar un paquete de diagnóstico sencillo que no incluya datos locales innecesarios. | Fases 2, 6 y 9. La lista separa confirmado, parcial, no probado y no compatible; la app no muestra compatibilidad confirmada por una mera expectativa o coincidencia de VID/PID. |

### Criterios de regresión añadidos al candidato final

- Al mapear botones se prueba cada control por separado y en combinaciones L3+R3, PS/touchpad y Guide/Back. Se comprueba que un combo configurable no secuestra dos botones que el juego espera recibir.
- Se ejecuta una prueba de asignación de usuario con DS4 y mando virtual, y otra con dos mandos virtuales si la arquitectura y API permiten crearlos. El resultado y los límites encontrados quedan documentados.
- La ronda incluye Switch Pro a través de 8BitDo Wireless USB Adapter 1, cada botón facial y la comparación de latencia con un solo dispositivo y con DS4 conectado. Si no se dispone del adaptador físico, ese caso queda marcado pendiente de prueba comunitaria y no se da por cerrado por un test host.
- Se distingue el Xbox 360 Play & Charge (alimentación) del receptor USB inalámbrico de datos. La compatibilidad con Xbox Series X/S y otros modelos se etiqueta según prueba real.
- Las instrucciones y la tabla final separan los requisitos de firmware/GoldHEN, el método de arranque y la compatibilidad efectiva de cada mando. El post de lanzamiento se conserva como intención/requisito funcional, mientras que el issue posterior es una contradicción a resolver empíricamente.

## Requisitos transversales: diagnóstico útil y UX de mando pulida

Este bloque amplía las fases 0, 1, 2, 6, 8 y 9. No se considerará terminado el rediseño si los errores siguen requiriendo que el usuario adivine qué datos recopilar o si la interfaz responde a botones pero resulta incómoda de recorrer con un mando.

### Sistema de registros y paquetes de diagnóstico

El propósito es que cualquier usuario pueda entregar un único artefacto que permita localizar en qué etapa falla el recorrido: USB/Bluetooth → transporte → reports → decoder/mapeo → pad virtual → asignación del usuario → entrada en el juego. No se enviará telemetría automáticamente; el usuario genera y comparte el informe cuando decida.

1. **Contrato versionado y correlación.** Definir eventos estructurados con `schema_version`, identificador de ejecución compartido entre Companion y payload, tiempo monotónico y fecha real si la consola la proporciona, componente, severidad, `event_code` estable, operación, estado anterior/nuevo, resultado y datos técnicos contextuales. Mantener compatibilidad de lectura al cambiar el esquema.
2. **Códigos que señalan el punto de fallo.** Cada operación con varias etapas registrará inicio, resultado y duración. Incluir retorno original de la API/errno, interfaz y endpoint USB, clase/protocolo/VID/PID, modo seleccionado/detectado, familia del decoder, tamaño/frecuencia de reports, número de informes ignorados/perdidos, creación y borrado del pad virtual y estado de asignación. Registrar `not attempted` cuando una etapa no se ejecuta, para separar fallo de ausencia de evidencia.
3. **Logs separados y correlacionables.** Mantener log de Companion y log del payload, con el mismo ID de ejecución cuando se puedan asociar. La Companion anotará versión/build, firmware, GoldHEN cuando sea detectable, pantalla/operación activa y acciones del usuario relevantes. El payload anotará enumeración, transporte, captura, decoder, mapeo, reconexión y API virtual. Mostrar en pantalla cuál archivo falta si el payload no llegó a iniciarse.
4. **Formato legible por personas y herramientas.** Usar JSON Lines versionado en UTF-8, una entrada por evento, escapes correctos y códigos estables; documentar campos y versiones. Las líneas deben poder copiarse en un issue y procesarse con una herramienta host sin conocer el orden de mensajes en la UI.
5. **Límites y señal/ruido.** Rotar con límites definidos inicialmente de 1 MiB para Companion y 2 MiB para payload, ajustables tras medir el volumen real. Nunca escribir cada frame o reintento como una línea idéntica. Deduplicar alertas, agrupar repeticiones con contador/intervalo, guardar los errores críticos antes de rotar y mostrar aviso cuando se trunque o no se pueda escribir.
6. **Detalle progresivo.** El modo normal registra transiciones y resúmenes. Un modo de diagnóstico temporal, activado explícitamente, puede recoger descriptores y una captura acotada de reports con ID de mando y duración, sin persistir indefinidamente datos crudos. Mostrar el tamaño aproximado y advertir antes de activar captura detallada.
7. **Exportación de un solo paquete.** Crear desde Diagnostics un `.xcpdiag` versionado, autónomo y limitado a 4 MiB como valor inicial. Será un contenedor de texto UTF-8 sin compresión, con cabecera de versión, manifiesto y secciones delimitadas por nombre, longitud y SHA-256 para poder validarlo y extraerlo en un PC sin librerías especiales. Incluirá versión/build, entorno, estado, extractos recientes de ambos logs, resumen USB/reportes/mapeo y la configuración efectiva necesaria. Si falta un archivo, incluir el motivo en el manifiesto en lugar de abortar la exportación.
8. **Privacidad antes de exportar.** No incluir IP local, nombres de usuario/perfiles de PS4, números de serie, MAC, credenciales, tokens, rutas privadas ni otros identificadores. Omitir strings USB de serie y reports crudos por defecto. Permitir una vista previa de archivos/campos y tamaño, confirmar la exportación y ofrecer volver atrás. Sin subida automática ni conexión remota para enviar el informe.
9. **Entrega clara al mantenedor.** Guardar el paquete en una ruta estable de `/data/AnyController/support/`, mostrar la ruta y explicar cómo copiarlo por FTP. Crear una plantilla de reporte en inglés con: modelo/revisión, VID:PID si se conoce, modo, cable o receptor, firmware, GoldHEN, versiones de Companion/payload, pasos de reproducción, resultado esperado/observado, frecuencia, última versión conocida que funcionaba y paquete `.xcpdiag`.
10. **Diagnóstico guiado.** Añadir pruebas paso a paso desde la Companion para enumeración, recepción de reports, botones/ejes, estado del pad virtual y asignación. Cada paso indica qué hacer, qué se esperaba, qué se observó y qué sección del informe contiene evidencia. Las pruebas no alteran ajustes ni AutoRun.

**Aceptación de diagnóstico.** Ante fallos simulados en cada etapa, el paquete identifica la última etapa correcta, la primera fallida y su código/retorno original; dos ejecuciones pueden distinguirse; los registros rotan sin crecer indefinidamente; el paquete se puede leer en un PC normal, no filtra los datos excluidos y permite investigar sin pedir al usuario que adivine qué líneas copiar. Si la app o el payload no inicia, el informe debe mostrar esa ausencia como hallazgo explícito.

### Investigación y calidad de la experiencia con el mando

Antes de cerrar pantallas se hará una revisión de patrones de OneFamily y de navegación de consola, y se probarán alternativas de foco con tareas reales. El modelo actual de foco geométrico es un punto de partida que se debe evaluar; no se da por correcto sólo porque compile.

1. **Mapa de tareas y navegación.** Dibujar recorridos completos para primer arranque/instalación, comprobar un mando, cambiar perfil y deadzone, activar/desactivar AutoRun y exportar diagnóstico. Para cada pantalla documentar entrada, control enfocado inicialmente, destinos con cada dirección, acción primaria, volver, salida y recuperación tras error.
2. **Auditoría de OneFamily y de la app actual.** Registrar comportamiento de cruceta, stick, botones de confirmar/cancelar, cambio de secciones, repetición al mantener, retorno al abrir/cerrar modal, conservación del foco tras actualizar contenido y prevención de acciones accidentales. Comparar cada patrón con el flujo equivalente de AnyController y justificar qué se adopta.
3. **Evaluar el foco con mando, no con ratón.** Comparar navegación geométrica frente a órdenes por grupo/columna en pantallas con tarjetas, listas y controles que aparecen condicionalmente. Evitar saltos diagonales sorprendentes, ciclos que saquen al usuario de su contexto y controles fuera de alcance. Si la disposición cambia, restaurar foco al control equivalente o moverlo a una posición predecible.
4. **Reglas de entrada consistentes.** Cruceta y stick deben navegar sin temblores; definir zona muerta de navegación, repetición inicial y repetición sostenida. Una pulsación debe producir una activación. Confirmar/cancelar, retroceso, cambio de sección y navegación horizontal de controles segmentados deben tener reglas estables y visibles en todas las pantallas.
5. **Prueba de mando aislada.** Al capturar o probar entradas, bloquear navegación normal de forma visible, exigir una acción explícita de empezar/detener y prevenir que un movimiento de stick, L3+R3 u otro combo active opciones del menú. Las teclas de salida siempre siguen disponibles.
6. **Modales y errores sin callejones.** Cada confirmación tiene foco inicial seguro; Cancel/Back cierra sin ejecutar; el foco no puede desaparecer detrás del modal. Errores explican el siguiente paso y permiten volver a Diagnostics o exportar el informe sin perder contexto.
7. **Legibilidad desde el sofá.** Revisar jerarquía, tamaño, contraste, longitud de líneas y duración de mensajes a distancia de TV, foco visible en fondo claro/oscuro, texto recortado y layout en resoluciones soportadas. No depender de color únicamente para comunicar estado.
8. **Revisión heurística antes de consola.** Hacer una pasada pantalla por pantalla en preview host con secuencias reproducibles de cruceta, stick, pulsación corta y botón mantenido. Registrar cada foco inaccesible, salto inesperado, repetición excesiva, doble activación, salida inconsistente y acción involuntaria; corregirlos antes de generar el candidato final.
9. **Validación consolidada en PS4.** En la única ronda manual de la versión candidata, completar las tareas de la tabla sin teclado/ratón y desde un mando real. Comprobar cruceta y stick, cambios rápidos de sección, mantener dirección, desconectar/reconectar, abrir/cancelar modales, prueba de inputs sin navegar accidentalmente y exportación del `.xcpdiag`.

**Aceptación de UX.** Todos los controles interactivos se alcanzan con el mando, se ve siempre cuál tiene foco, cada pantalla tiene una salida entendible, Back nunca ejecuta una operación, no hay doble activación por una pulsación y el foco se conserva o recupera de forma predecible. Un usuario completa los recorridos de instalación, configuración, prueba de mando y exportación sin navegar a ciegas ni depender de conocimientos del layout.

### Entregables obligatorios antes del PKG candidato

- Esquema de eventos y tabla de códigos de fallo documentados, con límites de tamaño y reglas de privacidad.
- Ejemplos de paquetes `.xcpdiag` de éxito, fallo de enumeración, ausencia de reports, decoder/mapeo incorrecto, fallo de pad virtual y fallo de asignación.
- Un extractor/validador host pequeño que abra el `.xcpdiag`, compruebe longitudes y hashes y escriba cada sección en una carpeta legible.
- Plantilla de reporte para testers y guía breve para descargar y adjuntar el paquete.
- Mapa de navegación/foco por pantalla, hallazgos de la auditoría de OneFamily y resultados de las secuencias con mando.
- Checklist de aceptación actualizado para que el test de consola valide tanto la investigación de fallos como la comodidad real de uso.

# Prueba integrada de AnyController Companion

El paquete de desarrollo reúne la app y el ELF. En la primera apertura, entra en **Installation** y confirma **Install**. Inicia el payload desde GoldHEN. La opción **AutoRun**, accesible con Triangle en Installation, se aplica al siguiente arranque de GoldHEN.

| Recorrido | Resultado que debe verse en PS4 11.00 |
| --- | --- |
| Salir con Options + Circle desde el menú | La PS4 vuelve a su inicio y el informe registra `shell.exit.dispatch`. |
| Instalar y restaurar | Diagnostics muestra el tamaño y SHA-256 que coinciden con el manifiesto. El fichero anterior se conserva durante el reemplazo. |
| Activar y desactivar AutoRun | La entrada de AnyController cambia y las de otros payloads siguen intactas. La copia anterior queda en `/data/GoldHEN/payloads.ini.anycontroller.bak`. |
| Ajustes y perfiles | Editar, cancelar y guardar. Comprobar la revisión guardada con Triangle. Probar un perfil automático al reconectar un VID/PID reconocido. |
| Remapeo digital | Intercambiar Cross y Circle, pulsarlos por separado y juntos, desactivar Share y comprobar que los gatillos mantienen su recorrido. Guardar el mapa en un perfil, reconectar y restaurar Default. |
| Editor HID | Conectar un mando Generic HID. Mantener un botón y localizar su uso con Triangle. Reasignarlo y guardar el perfil. Verificar también un botón que antes no tenía asignación y la persistencia tras reconectar. |
| Ejes HID y receptor Xbox 360 | Cambiar un eje del stick derecho a otro origen HID, guardar y comprobar el resultado con el perfil activo. Con el receptor oficial USB 045E:0719, probar arranque con el mando apagado, conexión, botones y sticks, apagado y reconexión. |
| Salida y sesiones | Probar la vibración y la luz desde Controllers. Con dos usuarios, cambiar de destino con L1/R1, verificar que solo responde el mando seleccionado y comprobar que cambiar de destino o salir restablece la luz. Revisar también una sesión vacía y el cierre de sesión con el test abierto. |
| Actualización firmada | Con una compilación que incorpore la clave pública de la publicación, revisar e instalar desde USB. Probar firma alterada, fichero sustituido tras la revisión y secuencia anterior. El instalador debe conservar el ELF previo ante un rechazo. |
| Descarga firmada en consola | Con esa misma clave y el archivo publicado en GitHub, abrir Installation y pulsar L1. Confirmar la descarga, su firma y su instalación. Repetir sin conexión, durante una cancelación, con una secuencia antigua y con el reloj fuera del periodo de validez del certificado. Ante un rechazo, el ELF instalado debe conservarse. |
| Prueba de mando | Comprobar botones, valores de sticks y gatillos. Probar L3+R3 en modo Xbox con el atajo desactivado y activado. |
| Desconexión y diagnóstico | Desconectar y reconectar el mando. En Diagnostics, revisar el estado reciente y los errores USB con Square. |
| Exportación | Crear un informe desde Support y comprobar que `tools/read_support.py` lee sus secciones. |

Registra modelo, firmware y tipo de conexión en cada prueba. El estado reciente refleja el último informe escrito por el payload. La identificación del mando combina VID y PID.

## Informe para testers

1. Abre **Support** en la Companion y guarda el informe. La pantalla muestra la ruta bajo `/data/AnyController/support/`.
2. Adjunta el archivo `.xcpdiag` y anota qué estabas haciendo cuando ocurrió el fallo. Incluye firmware, versión de GoldHEN, mando, cable o adaptador y si ocurre siempre o de forma intermitente.
3. Adjunta el código de error mostrado por la consola si lo hay. Los informes incluyen datos del dispositivo, errores USB reconocidos y rangos observados de entradas.
4. En PC, ejecuta `python tools/read_support.py informe.xcpdiag carpeta-nueva` para validar el informe y extraer sus secciones.

## Descarga desde PC

`python tools/download_release.py AnyController-Companion.pkg carpeta-existente` descarga el paquete de la última publicación estable si GitHub ofrece el archivo y su digest SHA-256. También admite `AnyController.elf`. La herramienta comprueba el tamaño y hash antes de publicar el archivo en la carpeta de destino. El paquete de Companion se instala con Package Installer.

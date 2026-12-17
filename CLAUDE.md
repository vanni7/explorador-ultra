# Explorador Ultra — guía operativa para el agente

Administrador de archivos en C++20 + Qt 6 Widgets (GPL-3.0-or-later). La especificación completa es `docs/SPEC.md`.
**Al iniciar cada sesión lee este archivo y `docs/STATUS.md`; al terminar, actualízalos.**

## Compilar y probar (Ubuntu)
```bash
export EU_QT_DIR=$HOME/Qt/6.12.0/gcc_64        # Qt instalado con aqtinstall
cmake --preset release && cmake --build --preset release
ctest --preset release
./build/release/bin/explorador-ultra         # añade --smoke-test para abrir y cerrar
```
Otros presets: `debug`, `asan` (ASan+UBSan), `tsan`.

## Medir
```bash
./build/release/bin/eu-bench mktree <carpeta-temporal> 100000
./build/release/bin/eu-bench listing|sort <carpeta>
./build/release/bin/eu-bench copy <archivo> <carpetaDestino>
./build/release/bin/eu-bench-ui open|cancel <carpeta>   # con la ventana real
```
Los resultados solo se anotan en `docs/BENCHMARKS.md` si se midieron de verdad.

## Convenciones
- Código, nombres de API en inglés; comentarios y documentación en español explicando el *porqué*.
- El dueño del proyecto no programa en C++: código explícito, sin trucos de plantillas, RAII y punteros inteligentes.
- Un módulo = una biblioteca CMake en `src/<módulo>` con cabeceras públicas en `include/eu/<módulo>/`, espacio de nombres `eu::<módulo>` y pruebas en `tests/<módulo>/`.
- Ningún módulo de núcleo enlaza Qt Widgets/Gui; solo `ui` y `app`.
- El hilo de interfaz nunca hace E/S de disco.
- Pruebas con archivos: solo en directorios temporales (`QTemporaryDir`). Para borrar carpetas temporales en la terminal, usa rutas literales, nunca variables.
- Decisiones técnicas → `docs/DECISIONS.md` (ADR). Herramientas instaladas → `docs/ENVIRONMENT.md`.
- Commits pequeños, en ramas por fase (`fase-1/...`), y fusión a `main` solo con la CI en verde.

## Entorno
- Equipo de desarrollo: Ubuntu 26.04 (los destinos oficiales 22.04 y 24.04 se cubren en la CI).
- VM de Windows del proyecto: `EU-Win11-Build` en `~/VMs` (VirtualBox). No tocar ninguna otra VM del equipo.
- macOS: solo GitHub Actions.

## Estado (2026-11-25)
Fases 1 a 6 entregadas (repositorio: github.com/vanni7/explorador-ultra), con puntos abiertos en cada `docs/INFORME_FASE_N.md` (sección E). Primera versión: **v0.1.0**.

**Siguiente:** lo decide el dueño. Para sacar otra versión: subir `VERSION` en `CMakeLists.txt`, fusionar a `main` con la CI verde y `git tag vX.Y.Z && git push origin vX.Y.Z`; el flujo `paquetes.yml` deja un borrador de versión con los paquetes (`docs/DISTRIBUCION.md`).
**El punto exacto donde seguir está siempre en la tabla «Punto de reanudación» de `docs/STATUS.md`**, que se actualiza (con commit y envío a GitHub) tras cada paso.

## Notas útiles
- Captura de la ventana sin pantalla: `XAUTHORITY=$(ls /run/user/1000/.mutter-Xwaylandauth.*) QT_QPA_PLATFORM=xcb ./build/release/bin/explorador-ultra --captura salida.png <carpeta>`.
- Tras añadir textos con `%n`: ejecutar `lupdate -pluralonly ...` y `python3 tools/fill_plurals.py` (instrucciones dentro del guion).
- Qt para Windows no se instala con aqtinstall 3.3.0: usar `tools/windows/fetch_qt_windows.py` (la CI ya lo hace).
- El motor de operaciones se compila como `eu_ops_engine` dentro de `src/trash/CMakeLists.txt` (necesita `eu_ops` y `eu_trash`); su código está en `src/ops`.
- Compilar y probar en la VM de Windows: arrancar `EU-Win11-Build` y ejecutar `tools/windows/build.cmd` con `VBoxManage guestcontrol` (ver `docs/ENVIRONMENT.md`); `tools/windows/run-test.cmd <prueba>` muestra la salida de una sola.
- TSan no ejecuta las pruebas con ventana (avisos falsos dentro de Qt y libdbus).
- Probar con ratón de verdad sin molestar al escritorio: `Xvfb :77 -screen 0 1280x800x24 &`, lanzar la aplicación con `DISPLAY=:77 QT_QPA_PLATFORM=xcb HOME=<carpeta de prueba>` y manejarla con `xdotool`; capturas con `import -display :77 -window root salida.png`. No usar `pkill -f` (mata también la propia terminal).
- Toda operación de archivos pedida desde la interfaz pasa por `ui::FileActions`; la ventana nunca llama al motor ni toca el disco. Las pruebas de ventana contestan a los diálogos con `MainWindow::setDeleteConfirmation` y `setRecoveryChoice`.
- No recorrer con `for` el `.value()` de un `Result` devuelto por una llamada (`for (x : f().value())`): el resultado ya está destruido. Guardarlo antes en una variable.
- Tras un corte de luz, si git dice «archivo de objeto … está vacío»: `find .git/objects -type f -empty -delete && git fetch origin` (lo enviado a GitHub se recupera; por eso se envía tras cada paso).
- Las pruebas que envían a la papelera en `/tmp` usan `/tmp/.PapeleraExploradorUltra` (unidad en memoria; se vacía al reiniciar).
- Los objetos de interfaz que lanzan tareas no deben usar `this` en el hilo de trabajo: capturar un `QPointer` y volver al hilo de interfaz con `QMetaObject::invokeMethod(qApp, ...)` (ver `Sidebar.cpp`).
- Comprimidos con contraseña (ADR-0015): la contraseña vive en `archive::setPassword` (memoria); RAR/7z cifrados van por `unrar`/7-Zip instalados (`src/archive/src/ExternalTool.cpp`). Las pruebas de ventana contestan al cuadro con `ui::setArchivePasswordAsker`.
- Búsqueda sin acentos (ADR-0016): `search::foldForSearch` es la única forma de plegar nombres; el índice guarda ese plegado en `entries.fold` (NULL si el nombre es ASCII). Si cambia el plegado, subir `schemaVersion` en `Index.cpp`.
- Resultados en miniaturas (ADR-0017): `BrowserPane::resultsThumbnailView()` comparte el modelo de selección con `resultsView()`; `resultsFileView()` dice cuál se ve. `ThumbnailView` sirve para carpeta o resultados: dentro, usar `itemCount/entryAt/pathAt`, nunca `m_model` (es nulo en resultados).

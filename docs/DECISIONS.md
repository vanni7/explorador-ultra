# Registro de decisiones (ADR)

Formato: contexto, decisión, alternativas y consecuencias. Las decisiones previas del usuario están en `SPEC.md` §1.

## ADR-0001 — Qt 6.12 LTS instalado con aqtinstall
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Contexto:** la especificación pide la LTS más reciente. Qt 6.12.0 salió el 30-sep-2026 y es LTS (soporte hasta 2031). La LTS anterior, 6.8, solo publica parches para clientes de pago (el último público es 6.8.3, de marzo de 2025). Ubuntu 26.04 trae Qt 6.10.2, que no es LTS, y cada Ubuntu trae una versión distinta.
- **Decisión:** usar Qt 6.12.x de los binarios oficiales, instalados con `aqtinstall` en el equipo y con `install-qt-action` en la CI: la misma versión en Linux, Windows y macOS.
- **Alternativas:** Qt del sistema (versión distinta en cada Ubuntu, imposible igualar con Windows/macOS); Qt 6.8.3 (sin parches públicos de seguridad).
- **Consecuencias:** el `.deb` y el AppImage deben incluir Qt dentro (no pueden depender del Qt de Ubuntu). **Pendiente de verificar en la CI** que Qt 6.12 admite Ubuntu 22.04 y macOS 13; si no, se recurre a 6.8.3 para esas plataformas o se sube el mínimo, con nuevo ADR.

## ADR-0002 — Interfaz con Qt Widgets (no Qt Quick)
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Contexto:** hay que elegir entre Widgets clásicos y Qt Quick/QML.
- **Decisión:** Qt Widgets, con el patrón modelo/vista (`QAbstractItemModel` + `QTreeView`/`QListView`).
- **Motivos:**
  1. Las vistas de Widgets ya están virtualizadas y probadas con cientos de miles de filas, con columnas ordenables, cabeceras, edición en línea (F2) y selección extendida: justo lo que pide §5.4.
  2. Aspecto y comportamiento nativos de escritorio: menús contextuales, arrastrar y soltar con otras aplicaciones, accesibilidad, diálogos e impresión (`QPrintPreviewDialog`) vienen hechos.
  3. Un solo lenguaje (C++). Con Quick habría además QML/JavaScript, más difícil de mantener para el dueño del proyecto.
  4. No exige GPU ni controladores gráficos sanos; importa en máquinas virtuales y equipos modestos (el de referencia tiene 8 GB).
  5. Barras de herramientas reorganizables y paneles acoplables (`QToolBar`, `QDockWidget`, `QSplitter`) existen de serie (§5.3).
- **Alternativas:** Qt Quick (animaciones más fluidas y aspecto más moderno "gratis", pero tablas, arrastrar y soltar entre aplicaciones, accesibilidad e impresión requieren mucho más trabajo propio); híbrido con `QQuickWidget` (dos tecnologías que mantener).
- **Consecuencias:** el aspecto moderno se logra con un `QStyle`/hoja de estilos propia y delegados pintados a mano (miniaturas, migas de pan). Las animaciones serán discretas (`QPropertyAnimation`). La reproducción de video en miniaturas usará `QVideoSink` pintando en el delegado.

## ADR-0003 — Origen de las dependencias
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Decisión:** en Linux, paquetes del sistema (`apt`) para desarrollar; en Windows y macOS, **vcpkg en modo manifiesto** (`vcpkg.json`, se añadirá cuando entre la primera biblioteca externa, en la Fase 1 con SQLite). Para los paquetes de Linux (.deb/AppImage) las bibliotecas se empaquetan junto a la aplicación.
- **Alternativas:** vcpkg también en Linux (compilaciones más lentas, sin beneficio al desarrollar); Conan (otra herramienta más que aprender).
- **Consecuencias:** las versiones pueden diferir entre Linux y Windows/macOS; `docs/DEPENDENCIES.md` fija la versión mínima admitida de cada una.

## ADR-0004 — Pruebas con Qt Test
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Decisión:** Qt Test + CTest. Ya viene con Qt (sin dependencia nueva), entiende los tipos de Qt en los mensajes de error, y trae `QSignalSpy`, `QTemporaryDir` y `QBENCHMARK`.
- **Alternativas:** GoogleTest (mejor para simulacros, pero es otra dependencia y no conoce `QString`).

## ADR-0005 — Listado de carpetas con API nativa por plataforma
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Contexto:** medido en este equipo con 100 000 archivos (ver `BENCHMARKS.md`): `readdir`+`fstatat` 0,20 s; `std::filesystem` 0,44 s; `QDirIterator` 0,76 s; `QDir::entryInfoList` 0,79 s y además no entrega nada hasta los 90 ms.
- **Decisión:** el módulo `fs` define una interfaz de listado progresivo y la implementa con la API nativa de cada sistema: `readdir`/`statx` en Linux, `FindFirstFileExW` con `FIND_FIRST_EX_LARGE_FETCH` en Windows (entrega tamaño y fechas sin llamada extra) y `getattrlistbulk` en macOS. `std::filesystem` queda como implementación de respaldo y de referencia en pruebas.
- **Consecuencias:** tres implementaciones que mantener, cubiertas por las mismas pruebas. Las de Windows y macOS no están medidas todavía.

## ADR-0006 — Ajuste de las metas de rendimiento
- **Fecha:** 2026-11-11 · **Estado:** aceptada (provisional)
- **Contexto:** §4 pide medir una línea base y ajustar. El equipo de desarrollo (Ryzen 7 2700X, 60 GB) es más potente que el de referencia, así que las metas de §4 **se mantienen** para el equipo de referencia y se añaden metas más exigentes para este equipo, donde sí se puede medir.
- **Decisión (equipo de desarrollo, SSD, caché caliente):**
  | Escenario | Meta §4 | Línea base medida | Meta en este equipo |
  |---|---|---|---|
  | Listar 100 000 archivos, completo | < 3 s | nativo `gio` 0,65 s; `readdir` 0,20 s | **< 1 s** con orden incluido |
  | Primeros elementos visibles | < 300 ms | 200 elementos leídos en ~1 ms | **< 100 ms** |
  | Filtrado local, 100 000 elementos | < 100 ms | 17 ms (un hilo, sin optimizar) | **< 50 ms** |
  | Orden natural, 100 000 nombres | — | 247 ms (un hilo) | en segundo plano; nunca en el hilo de interfaz |
  | Copia grande sin verificación | ≥ 90 % de la nativa | `cp` 373–418 MB/s; bucle propio 405–443 MB/s | se mantiene ≥ 90 % |
- **Pendiente:** medir con caché fría, en HDD y USB, en Windows (VM) y con recursos limitados a 4 núcleos/8 GB para aproximar el equipo de referencia. Bloqueo de interfaz, memoria e índice se medirán cuando exista el código (Fases 1 y 2).

## ADR-0007 — PDF con Qt PDF
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Decisión:** Qt PDF (módulo oficial, LGPL-3/GPL-3, basado en PDFium) para miniaturas, previsualización, texto e impresión de PDF.
- **Alternativas:** Poppler (GPL, compatible, pero su versión Qt6 va atada al Qt del sistema y es laboriosa de compilar en Windows/macOS).

## ADR-0008 — El equipo de desarrollo usa Ubuntu 26.04
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Contexto:** §1 fija Ubuntu 22.04 y 24.04 como mínimos, pero este equipo se actualizó a 26.04 el 4-nov-2026.
- **Decisión:** desarrollo y pruebas manuales en 26.04; 22.04 y 24.04 se compilan y prueban en la CI, y los paquetes se generan en 22.04 (la glibc más antigua) para que funcionen en las tres. Se propone añadir 26.04 a la lista oficial (ver informe de la Fase 0).
- **Consecuencias:** las pruebas manuales de interfaz en 22.04/24.04 necesitarían una VM de Ubuntu; se creará si el usuario lo pide.

## ADR-0009 — VM de Windows dedicada al proyecto
- **Fecha:** 2026-11-11 · **Estado:** aceptada
- **Contexto:** ya existía una VM personal del usuario en el equipo.
- **Decisión:** crear una VM aparte, `EU-Win11-Build` (Windows 11 Enterprise de evaluación 26H2 en español, 4 CPU, 8 GB, disco de 100 GB dinámico en `~/VMs`), para no alterar la del usuario y poder usar instantáneas y reinstalar sin riesgo.
- **Consecuencias:** la evaluación dura 90 días (hasta ~9-feb-2027); después se reinstala con el mismo procedimiento o se reactiva con `slmgr /rearm`. Windows 10 22H2 no se prueba en VM por ahora: Microsoft dejó de darle soporte en octubre de 2025 (ver informe, sección B).

## ADR-0010 — Aprobación de la Fase 1 y repositorio público
- **Fecha:** 2026-11-11 · **Estado:** aceptada (instrucción del usuario)
- **Decisión:** el usuario aprobó iniciar la Fase 1. El repositorio se publica en GitHub como `explorador-ultra` (público, para disponer de runners de macOS). Los commits usan el correo `noreply` de la cuenta de GitHub.
- **Consecuencias:** desde este punto se aplica la regla 15 de §25: ramas por fase y fusión a `main` solo con la CI en verde.

## ADR-0011 — SQLite a través de Qt SQL
- **Fecha:** 2026-11-11 · **Estado:** aceptada (sustituye la parte de SQLite de ADR-0003)
- **Contexto:** el historial, las etiquetas y el índice necesitan SQLite. Los binarios oficiales de Qt 6.12 ya traen el controlador `QSQLITE` con SQLite 3.53.4 incluido, compilado con FTS5 y seguro entre hilos (comprobado en Linux).
- **Decisión:** usar Qt SQL (`QSqlDatabase`, controlador `QSQLITE`) en lugar de enlazar SQLite por separado. Cada hilo abre su propia conexión; las bases van en modo WAL.
- **Alternativas:** SQLite del sistema en Linux y vcpkg en Windows/macOS (versiones distintas por plataforma y una dependencia más que empaquetar).
- **Consecuencias:** la misma versión de SQLite en las tres plataformas y sin vcpkg por ahora. El módulo `journal` depende de `Qt6::Sql`. Si en la Fase 2 el índice necesitara funciones de SQLite que Qt SQL no expone, se reevaluará.

## ADR-0012 — Nombre y estructura de la papelera
- **Fecha:** 2026-11-11 · **Estado:** aceptada (precisa SPEC §10)
- **Contexto:** §10 pide una carpeta `PapeleraExploradorUltra` por volumen, oculta "según la convención de cada plataforma". En Linux y macOS, oculto significa nombre con punto inicial; en Windows es un atributo. Un mismo disco externo puede usarse en los tres sistemas.
- **Decisión:** la carpeta se llama `.PapeleraExploradorUltra` en todas las plataformas y en Windows recibe además el atributo de oculto. Dentro, cada elemento ocupa `<id>/<nombre original>` y `<id>.info` (JSON con ruta original, fecha, tamaño e id). El `.info` se escribe antes de mover el elemento.
- **Alternativas:** nombre sin punto y archivo `.hidden` (solo lo respetan algunos exploradores de Linux).
- **Consecuencias:** en el disco del sistema de Linux la papelera queda en `~/.PapeleraExploradorUltra` (la raíz no es escribible). Los `.info` cuyo id no coincide con su nombre de archivo se ignoran, para que un archivo manipulado no pueda apuntar fuera de la papelera.

## ADR-0013 — Servicio de NTFS: proceso aparte, sin Qt, solo lectura y con la identidad de quien pregunta
- **Fecha:** 2026-11-21 · **Estado:** aceptada (concreta SPEC §6.4 y la Fase 5)
- **Contexto:** leer el diario de cambios (USN Journal) y la MFT de NTFS exige abrir el volumen, cosa que solo pueden los administradores. La aplicación no debe pedir privilegios (§23), así que hace falta un servicio opcional que corre como LocalSystem y contesta por una tubería con nombre. Un servicio así es una puerta a privilegios de sistema si se hace mal.
- **Decisión:** `eu-indexsvc.exe`, un ejecutable aparte **sin Qt** (C++ estándar y Win32, con el entorno de ejecución dentro: `/MT`), que al instalarse se copia a `Archivos de programa\Explorador Ultra\servicio` (solo los administradores pueden cambiarlo) y se registra con inicio automático diferido, reinicio si se cae y solo los privilegios que usa. **Solo lee:** nunca crea ni borra el diario. La tubería `\\.\pipe\explorador-ultra-indice` rechaza clientes remotos y a los usuarios solo les da leer y escribir datos (no crear instancias, para que nadie se haga pasar por el servicio); la aplicación comprueba además que el proceso al otro lado es el del servicio instalado. Protocolo de líneas de texto con campos separados por tabuladores (`eu/index/UsnProtocol.h`, compartido). "cambios" devuelve **carpetas**, no archivos, y las resuelve **suplantando al cliente** (`ImpersonateNamedPipeClient` + `OpenFileById` con permiso de listar): solo salen las que esa persona puede ver. "recuento" de la MFT solo devuelve números. Errores al Visor de eventos, nunca a archivos (un servicio que escribe como SYSTEM donde un usuario puede crear enlaces es un riesgo conocido). En la aplicación, `ChangeJournal` (`eu::index`) con el cliente en Windows y nada en las demás plataformas; `IndexService` lo usa al arrancar (y si se pierden avisos) para poner al día solo las carpetas cambiadas desde la posición guardada en el índice; si no hay servicio, el diario se recreó, la posición ya no está o cambiaron más de 5000 carpetas, recorre la unidad como siempre.
- **Alternativas:** Qt en el servicio (más DLL junto a algo que corre como SYSTEM y que habría que proteger igual); leer el diario sin privilegios con `FSCTL_READ_UNPRIVILEGED_USN_JOURNAL` (devuelve registros filtrados y no da la posición de forma fiable para todo el volumen); construir el índice entero desde la MFT (más rápido la primera vez, pero la MFT no trae tamaños ni fechas fiables y daría nombres de carpetas que el usuario no puede ver).
- **Consecuencias:** el primer recorrido de una unidad sigue siendo un recorrido normal (con el recuento de la MFT para mostrar el avance en %); lo que se acelera es cada arranque posterior. La posición guardada es siempre conservadora (se prefiere releer alguna carpeta de más a saltarse un cambio).

## ADR-0014 — Los índices solo se ponen al día al abrir la aplicación o al pedirlo
- **Fecha:** 2026-12-11 · **Estado:** aceptada (cambia el seguimiento continuo de SPEC §6.4 y §6.5 en la aplicación)
- **Contexto:** con varias unidades grandes indexadas, Linux no puede vigilar todas sus carpetas (límite de inotify), así que cada 30 minutos se volvían a recorrer enteras, y cada aviso de cambio lanzaba otra puesta al día. Al mover o copiar archivos, esos recorridos de otras unidades competían por el disco y retrasaban la operación. El dueño pidió que el índice solo se actualice al abrir la aplicación o cuando él lo indique en el menú.
- **Decisión:** `IndexService` y `ContentIndexService` tienen `setAutomaticUpdates(bool)` (de fábrica `true`, como antes) y la ventana principal lo pone a `false`. Así no hay repaso periódico y los avisos del sistema solo se **apuntan** en memoria (sin tocar el disco); `IndexService::updateNow()` (Ver → Actualizar los índices ahora) anota lo apuntado o, si la vigilancia es parcial o se perdieron avisos, recorre la unidad entera. La puesta al día del arranque no cambia.
- **Alternativas:** quitar la vigilancia del todo (cada actualización a mano sería un recorrido completo); dejar la automática y solo retrasarla mientras hay operaciones en marcha (no es lo que pidió el dueño).
- **Consecuencias:** hasta que se actualice, una búsqueda por índice puede no ver lo creado o movido en la sesión («Verificar en disco» sigue recorriendo las carpetas). La ventana del índice lo dice: «Hay cambios sin anotar: pulsa «Actualizar ahora»». **Ajuste del 16-dic:** en Windows el sistema avisa con retraso de que cambió la fecha de una carpeta en la que se escribió antes; esos avisos llegaban durante el recorrido del arranque y dejaban siempre «cambios sin anotar». Ahora, lo avisado mientras se pone al día (hasta 64 carpetas) se mira al terminar, dentro de la misma puesta al día; releer una carpeta no genera avisos, así que no se repite.

## ADR-0015 — Comprimidos con contraseña: ZIP con libarchive; RAR y 7z con un programa externo
- **Fecha:** 2026-12-11 · **Estado:** aceptada (amplía SPEC §15)
- **Contexto:** al abrir o extraer un RAR con contraseña salía «RAR encryption support unavailable.»: libarchive lee RAR y 7z, pero no los descifra. El dueño pidió poder descomprimirlos. No había ningún cuadro para pedir contraseñas: las entradas cifradas (también las de un ZIP) se omitían.
- **Decisión:** (1) `archive::setPassword()` guarda la contraseña de cada comprimido **solo en memoria** durante la sesión; listar o extraer sin ella (o con una equivocada) devuelve el nuevo `ErrorCode::PasswordRequired`, la interfaz la pide (`ui::askArchivePassword`) y repite lo que hacía (entrar, abrir un archivo de dentro o extraer). (2) Los **ZIP** cifrados los descifra libarchive con esa contraseña. (3) Los **RAR y 7z** cifrados (o que libarchive no sepa leer) se pasan a un programa ya instalado: `unrar` para RAR y, si no está, `7zz`/`7z`; 7-Zip para 7z (`src/archive/src/ExternalTool.cpp`). El programa extrae a una carpeta provisional `.eu-extrayendo-…` dentro del destino y de ahí se pasa al destino con las reglas de siempre (nada fuera, nada a través de enlaces, nada sobrescrito, topes contra bombas comprobados antes con la lista). Fuera de Windows la contraseña se le da por su entrada estándar, no en la línea de órdenes (la vería cualquiera con `ps`); en Windows va como opción `-p`.
- **Alternativas:** incluir el código de UnRAR (su licencia prohíbe usarlo para recrear el compresor: incompatible con la GPL-3 del proyecto, no se podría distribuir); enlazar la biblioteca de 7-Zip (no hay API estable y el 7-Zip de Debian/Ubuntu viene sin RAR); esperar a que libarchive descifre RAR (no está previsto).
- **Consecuencias:** sin `unrar` ni 7-Zip instalados, un RAR/7z cifrado no se abre y se dice qué instalar (el .deb los sugiere). Las pruebas de RAR/7z cifrados se saltan donde falte el programa (la CI); las de ZIP corren siempre. Los comprimidos de prueba de `tests/archive/data` se hicieron con `rar` 7.20 y `7z` 26.00 (contraseña `clave123`). **Sin probar en Windows ni macOS** (búsqueda en `Archivos de programa\WinRAR` y `\7-Zip`, `-scfr` de unrar, contraseña por `-p`). En Windows la carpeta provisional no queda oculta mientras dura la extracción.

## ADR-0016 — Nombres sin distinguir acentos; columna plegada en el índice; fechas desde un cuadro
- **Fecha:** 2026-12-16 · **Estado:** aceptada (cambia SPEC §6.1: antes los acentos contaban)
- **Contexto:** el dueño pidió que buscar `ArChivo_accion` encuentre `Archivo_Acción.docx` y poder buscar lo creado o modificado entre dos fechas sin escribir la sintaxis.
- **Decisión:** (1) Sin «Distinguir mayúsculas…», los términos de nombre se comparan con `search::foldForSearch` (descomposición NFD, se quitan las marcas no espaciadoras y se pliegan mayúsculas): `ó`→`o`, `ñ`→`n`. El nombre plegado solo se calcula si tiene letras fuera de ASCII y la consulta lo necesita; los filtros (`ext:`, `regex:`…) siguen viendo el nombre en NFC. Con la opción activada cuentan mayúsculas y acentos. (2) El índice de nombres guarda la columna `fold` (el nombre plegado, NULL si es ASCII, para no crecer) y filtra con `COALESCE(fold, name) LIKE ?`; las pistas ya plegadas valen aunque no sean ASCII. Versión del esquema 2: los índices anteriores se vacían y se rehacen solos. (3) «Buscar por fechas…» escribe en el buscador el filtro `modified:`/`created:` (con `OR` para «creado o modificado») en vez de llevar un estado aparte: la búsqueda sigue entera en `SearchSpec.query`, así Atrás, el historial y «Buscar de nuevo» la repiten igual.
- **Alternativas:** función SQL propia registrada en SQLite (exige el sqlite3.h del que trae Qt en cada plataforma); clases `GLOB` con variantes acentuadas (no cubre nombres NFD de macOS); quitar las pistas en modo plegado (búsquedas por índice de segundos en vez de décimas).
- **Consecuencias:** el primer arranque tras actualizar vuelve a crear los índices de nombres. El contenido de los archivos sigue distinguiendo acentos. Sin probar aún en Windows ni macOS fuera de la CI.

## ADR-0017 — Los resultados de búsqueda se ven en miniaturas o en detalle, según la vista de la pestaña
- **Fecha:** 2026-12-16 · **Estado:** aceptada (amplía SPEC §5.3 y §5.5 a los resultados)
- **Contexto:** el dueño pidió ver los resultados de la búsqueda en miniatura o en detalle según la vista que tenga elegida al buscar. Hasta ahora siempre salían en la lista de detalle.
- **Decisión:** `ThumbnailView` acepta, además de un `DirectoryModel`, un `SearchResultsModel` (segundo constructor); el delegado lee cada fila con `itemCount()/entryAt()/pathAt()/sizeTextAt()` y no conoce el modelo. En los resultados no se renombra ni se suelta nada (como en la lista). La página de resultados de `BrowserPane` tiene una pila con la lista y las miniaturas, que **comparten el modelo de selección** de la lista: todo lo que ya leía `m_resultsView->selectionModel()` (seleccionados, previsualización, abrir, menú) sirve igual. Al buscar se enseña la que corresponde a `viewMode()` (Miniaturas → miniaturas; Detalles o Columnas → lista, porque los resultados no son un árbol de carpetas). Cambiar de vista con los resultados a la vista también cambia entre las dos.
- **Alternativas:** guardar la vista con la búsqueda en la ubicación `buscar:` (complicaría el historial y la sesión sin ganar nada: la vista ya es de la pestaña); una clase de miniaturas aparte (duplicaría el pintado, la reproducción en línea y el zum).
- **Consecuencias:** las miniaturas de resultados usan el mismo servicio, tamaño (Ctrl + rueda) y reproductor que las de la carpeta. En miniaturas no hay encabezados para ordenar: se conserva el orden elegido en la lista.

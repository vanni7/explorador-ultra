# Cada módulo tiene su propia carpeta de pruebas (Qt Test, ver ADR-0004).
set(EU_TEST_LOGS "${CMAKE_BINARY_DIR}/test-logs")
file(MAKE_DIRECTORY "${EU_TEST_LOGS}")

function(eu_add_test name)
    qt_add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE eu::core eu::tasks eu::fs eu::search eu::index eu::thumbs eu::meta eu::archive eu::content eu::rename eu::organize eu::sync eu::dupes eu::similar eu::tags eu::journal eu::ops eu::trash eu::ops_engine eu::ui Qt6::Test)
    eu_target_defaults(${name})
    # Los límites de tiempo solo tienen sentido en compilaciones optimizadas:
    # con sanitizers o en Debug todo va muchas veces más lento.
    if(NOT EU_SANITIZER AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        target_compile_definitions(${name} PRIVATE EU_CHECK_TIMINGS)
    endif()
    # Programa de consola también en Windows (qt_standard_project_setup los
    # hace de ventana): si no, la CI no recoge lo que escribe la prueba y un
    # fallo queda sin explicar.
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE FALSE MACOSX_BUNDLE FALSE)
    # El informe va a la salida y también a build/<preset>/test-logs: si la
    # salida se pierde (ha pasado en el Windows de la CI), queda el archivo.
    add_test(NAME ${name} COMMAND ${name} -o "${EU_TEST_LOGS}/${name}.txt,txt" -o "-,txt")
    # Las pruebas no necesitan pantalla: así corren igual en la CI.
    # QT_QPA_PLATFORM: las pruebas no necesitan pantalla.
    # QTEST_FUNCTION_TIMEOUT: Qt corta a los 5 min cada función de prueba; la
    # de 100 000 archivos se acerca a eso en las máquinas lentas de la CI.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTEST_FUNCTION_TIMEOUT=900000")
    if(WIN32)
        # En Windows la plataforma "offscreen" no encuentra fuentes (busca en
        # Qt/lib/fonts): sin ellas no se dibuja texto, p. ej. en los PDF de prueba.
        file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" eu_windows_fonts)
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "QT_QPA_FONTDIR=${eu_windows_fonts}")
    endif()
    if(EU_SANITIZER MATCHES "thread")
        # Falsos avisos dentro de Qt, que no está instrumentado (ver tsan.supp).
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT
                     "TSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tsan.supp")
    endif()
endfunction()

eu_add_test(test_core_natural_compare core/test_natural_compare.cpp)
eu_add_test(test_core_error core/test_error.cpp)
eu_add_test(test_core_size_format core/test_size_format.cpp)
eu_add_test(test_core_file_name core/test_file_name.cpp)
eu_add_test(test_core_log core/test_log.cpp)
eu_add_test(test_core_crash_report core/test_crash_report.cpp)
# Programa auxiliar que se cae a propósito (prueba del registro de fallos).
qt_add_executable(eu-crash-report-helper core/crash_report_helper.cpp)
set_target_properties(eu-crash-report-helper PROPERTIES WIN32_EXECUTABLE FALSE MACOSX_BUNDLE FALSE)
if(UNIX AND NOT APPLE)
    set_target_properties(eu-crash-report-helper PROPERTIES ENABLE_EXPORTS ON)   # nombres en la pila, como la app
endif()
target_link_libraries(eu-crash-report-helper PRIVATE eu::core Qt6::Core)
eu_target_defaults(eu-crash-report-helper)
add_dependencies(test_core_crash_report eu-crash-report-helper)
eu_add_test(test_tasks_scheduler tasks/test_scheduler.cpp)
eu_add_test(test_fs_directory_lister fs/test_directory_lister.cpp)
eu_add_test(test_fs_volumes_watcher fs/test_volumes_watcher.cpp)
eu_add_test(test_fs_device_map fs/test_device_map.cpp)
eu_add_test(test_search_query search/test_query.cpp)
eu_add_test(test_search_searcher search/test_searcher.cpp)
eu_add_test(test_index index/test_index.cpp)
eu_add_test(test_index_tree_watcher index/test_tree_watcher.cpp)
eu_add_test(test_index_service index/test_index_service.cpp)
eu_add_test(test_index_usn_protocol index/test_usn_protocol.cpp)
if(WIN32)
    # El servicio de NTFS de verdad: en modo consola y, en la CI, instalado.
    eu_add_test(test_index_journal_service index/test_journal_service.cpp)
    add_dependencies(test_index_journal_service eu-indexsvc)
endif()
eu_add_test(test_content_index index/test_content_index.cpp)
eu_add_test(test_rename rename/test_rename.cpp)
eu_add_test(test_organize organize/test_organize.cpp)
eu_add_test(test_sync sync/test_sync.cpp)
eu_add_test(test_dupes dupes/test_dupes.cpp)
eu_add_test(test_tags tags/test_tags.cpp)
eu_add_test(test_archive archive/test_archive.cpp)
# Comprimidos con contraseña ya hechos (no se pueden crear RAR con software libre).
target_compile_definitions(test_archive PRIVATE EU_ARCHIVE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/archive/data")
eu_add_test(test_ui_entry_sort ui/test_entry_sort.cpp)
eu_add_test(test_ui_file_actions ui/test_file_actions.cpp)

# Las pruebas que crean una QApplication no se ejecutan con TSan: Qt y libdbus
# no están compilados con ese detector y dan avisos falsos dentro de sus
# propias bibliotecas. TSan sigue cubriendo core, tasks, fs, journal, ops y trash.
# Miniaturas y metadatos tampoco: Qt reparte el escalado de imágenes en su
# propio grupo de hilos, sin instrumentar, y TSan da carreras dentro de Qt.
if(NOT EU_SANITIZER MATCHES "thread")
    eu_add_test(test_thumbs thumbs/test_thumbs.cpp)
    eu_add_test(test_similar similar/test_similar.cpp)
    eu_add_test(test_meta meta/test_meta.cpp)
    eu_add_test(test_content content/test_content.cpp)
    eu_add_test(test_ui_directory_model ui/test_directory_model.cpp)
    eu_add_test(test_ui_main_window ui/test_main_window.cpp)
    target_compile_definitions(test_ui_main_window PRIVATE EU_ARCHIVE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/archive/data")
endif()
eu_add_test(test_journal journal/test_journal.cpp)
eu_add_test(test_ops_file_ops ops/test_file_ops.cpp)
eu_add_test(test_trash trash/test_trash.cpp)

# Programa auxiliar que se mata a mitad de una operación (pruebas de recuperación).
qt_add_executable(eu-crash-helper ops/crash_helper.cpp)
set_target_properties(eu-crash-helper PROPERTIES WIN32_EXECUTABLE FALSE MACOSX_BUNDLE FALSE)
target_link_libraries(eu-crash-helper PRIVATE eu::ops_engine Qt6::Core)
eu_target_defaults(eu-crash-helper)

eu_add_test(test_ops_engine ops/test_engine.cpp)
add_dependencies(test_ops_engine eu-crash-helper)
if(TARGET test_ui_main_window)
    add_dependencies(test_ui_main_window eu-crash-helper)
endif()

# Las pruebas de miniaturas y de la ventana usan el proceso auxiliar.
foreach(test_name test_thumbs test_ui_main_window)
    if(TARGET ${test_name})
        add_dependencies(${test_name} eu-thumbnailer)
    endif()
endforeach()

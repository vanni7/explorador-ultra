// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Interno del módulo archive: lo que libarchive no sabe hacer (RAR y 7z
// cifrados) se le pide a un programa aparte ya instalado: `unrar` o 7-Zip.
// Ver ADR-0015 en docs/DECISIONS.md.

#include "eu/archive/Archive.h"

namespace eu::archive::detail {

/// Formatos que se pueden pasar a un programa externo.
enum class ToolFormat {
    None,       ///< Ni RAR ni 7z: solo libarchive.
    Rar,
    SevenZip,
};

/// Qué es el archivo, mirando sus primeros bytes (no la extensión).
ToolFormat toolFormatOf(const QString &archivePath);

/// Hay instalado un programa que abre ese formato.
bool toolAvailable(ToolFormat format);
void setToolsEnabled(bool enabled);

/// Error que explica que hace falta instalar un programa para ese formato.
core::Error toolMissingError(ToolFormat format, const QString &archivePath);

/// Lista el comprimido con el programa externo. `password` vacía: sin
/// contraseña (si hacía falta para leer la lista, PasswordRequired).
core::Result<QList<ArchiveEntry>> listWithTool(const QString &archivePath, ToolFormat format, const QString &password,
                                               const tasks::CancelToken &cancel, const Limits &limits);

/// Extrae con el programa externo, con las mismas reglas que extractArchive:
/// el programa escribe en una carpeta provisional dentro de `root` y de ahí
/// se pasa al destino solo lo que es seguro y no existía.
core::Result<ExtractResult> extractWithTool(const QString &archivePath, ToolFormat format, const QString &root,
                                            const ExtractOptions &options, const QString &password,
                                            const tasks::CancelToken &cancel, const ProgressCallback &progress);

/// `path` está dentro de `root` (o es `root`), comparando rutas ya limpias.
bool isInside(const QString &path, const QString &root);

/// Alguna carpeta entre `root` y `path` es un enlace: escribir a través de
/// ella podría acabar fuera del destino.
bool passesThroughLink(const QString &path, const QString &root);

} // namespace eu::archive::detail

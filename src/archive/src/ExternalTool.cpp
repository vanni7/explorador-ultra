// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#include "ExternalTool.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <atomic>
#include <cstdio>
#include <functional>

namespace eu::archive::detail {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("eu::archive", text);
}

std::atomic<bool> g_toolsEnabled{true};

/// El programa externo elegido. Los dos que se conocen hablan distinto:
/// `unrar` (RARLAB) y la familia de 7-Zip (`7zz`, `7z`, `7za`).
struct Tool
{
    QString program;
    bool isUnrar = false;
    bool valid() const { return !program.isEmpty(); }
};

/// Carpetas donde suelen estar, además de las del PATH: en Windows los
/// instaladores no las añaden al PATH, y en macOS un programa con ventana no
/// hereda el PATH de la terminal (Homebrew queda fuera).
QStringList extraFolders()
{
    QStringList folders;
#if defined(Q_OS_WIN)
    for (const char *variable : {"ProgramW6432", "ProgramFiles", "ProgramFiles(x86)"}) {
        const QString base = QDir::fromNativeSeparators(qEnvironmentVariable(variable));
        if (!base.isEmpty()) {
            folders.append(base + QStringLiteral("/WinRAR"));
            folders.append(base + QStringLiteral("/7-Zip"));
        }
    }
#elif defined(Q_OS_MACOS)
    folders = {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin")};
#endif
    return folders;
}

QString findProgram(const QStringList &names)
{
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }
    const QStringList extra = extraFolders();
    if (!extra.isEmpty()) {
        for (const QString &name : names) {
            const QString found = QStandardPaths::findExecutable(name, extra);
            if (!found.isEmpty()) {
                return found;
            }
        }
    }
    return {};
}

Tool findTool(ToolFormat format)
{
    if (!g_toolsEnabled.load() || format == ToolFormat::None) {
        return {};
    }
    if (format == ToolFormat::Rar) {
        // Primero unrar: el 7-Zip de algunas distribuciones (Debian, Ubuntu)
        // viene sin el descompresor de RAR.
        const QString unrar = findProgram({QStringLiteral("unrar")});
        if (!unrar.isEmpty()) {
            return Tool{unrar, true};
        }
        return Tool{findProgram({QStringLiteral("7zz"), QStringLiteral("7z")}), false};
    }
    return Tool{findProgram({QStringLiteral("7zz"), QStringLiteral("7z"), QStringLiteral("7za"), QStringLiteral("7zr")}),
                false};
}

struct ToolRun
{
    bool started = false;
    bool cancelled = false;
    int exitCode = -1;
    /// Lo que escribió el programa: todo (listar) o solo el final (extraer:
    /// con un millón de archivos serían cientos de megas de "Extracting…").
    QByteArray output;
};

/// Ejecuta el programa y espera a que acabe, atendiendo a la cancelación. Se
/// llama desde un hilo de trabajo, nunca desde el de la interfaz.
ToolRun runTool(const Tool &tool, const QStringList &arguments, const QString &password, bool keepAllOutput,
                const tasks::CancelToken &cancel, const std::function<void(const QByteArray &)> &onChunk)
{
    ToolRun run;
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
#if defined(Q_OS_LINUX)
    // Los nombres con acentos salen bien solo con un locale UTF-8.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString locale = environment.value(QStringLiteral("LC_ALL"),
                                             environment.value(QStringLiteral("LC_CTYPE"),
                                                               environment.value(QStringLiteral("LANG"))));
    if (!locale.contains(QLatin1String("utf"), Qt::CaseInsensitive)) {
        environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
        process.setProcessEnvironment(environment);
    }
#endif
    process.start(tool.program, arguments);
    if (!process.waitForStarted(10000)) {
        return run;
    }
    run.started = true;
#ifndef Q_OS_WIN
    // La contraseña se da por la entrada del programa (que la pide al no
    // encontrarla en sus opciones), no en la línea de órdenes: ahí la vería
    // cualquier usuario del equipo con `ps`. Al cerrar la entrada, si no era
    // la buena, el programa no puede volver a preguntar y termina.
    if (!password.isEmpty()) {
        process.write(password.toUtf8() + '\n');
    }
#else
    Q_UNUSED(password);
#endif
    process.closeWriteChannel();
    const qsizetype tailSize = 16 * 1024;
    while (true) {
        if (process.state() != QProcess::NotRunning) {
            process.waitForReadyRead(100);
        }
        const QByteArray chunk = process.readAll();
        if (!chunk.isEmpty()) {
            run.output.append(chunk);
            if (!keepAllOutput && run.output.size() > 2 * tailSize) {
                run.output = run.output.right(tailSize);
            }
            if (onChunk) {
                onChunk(chunk);
            }
        } else if (process.state() == QProcess::NotRunning) {
            break;
        }
        if (cancel.isCancelled()) {
            process.kill();
            process.waitForFinished(5000);
            run.cancelled = true;
            return run;
        }
    }
    run.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    return run;
}

/// Cómo se le da la contraseña en sus opciones. Fuera de Windows va por la
/// entrada (ver runTool) y aquí solo se dice "no preguntes" cuando no hay.
QStringList passwordArguments(const Tool &tool, const QString &password)
{
    if (password.isEmpty()) {
        // unrar: "-p-" = no preguntar. 7-Zip: "-p" = contraseña vacía.
        return {tool.isUnrar ? QStringLiteral("-p-") : QStringLiteral("-p")};
    }
#ifdef Q_OS_WIN
    return {QStringLiteral("-p") + password};
#else
    return {};
#endif
}

bool saysWrongPassword(const QByteArray &output)
{
    const QByteArray lower = output.toLower();
    return lower.contains("incorrect password") || lower.contains("password is incorrect")
        || lower.contains("wrong password");
}

core::Error passwordError(const QString &archivePath, bool hadPassword)
{
    return core::Error{core::ErrorCode::PasswordRequired,
                       hadPassword ? tr("La contraseña no es correcta") : tr("Este comprimido está protegido con contraseña"),
                       archivePath, 0};
}

core::Error cancelledError(const QString &archivePath)
{
    return core::Error{core::ErrorCode::Cancelled, tr("Cancelado"), archivePath, 0};
}

/// Las últimas líneas con texto de lo que dijo el programa, para explicar un fallo.
QString lastLines(const QByteArray &output)
{
    QString text = QString::fromUtf8(output);
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.remove(QLatin1Char('\b'));
    QStringList kept;
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (qsizetype i = lines.size() - 1; i >= 0 && kept.size() < 3; --i) {
        const QString line = lines.at(i).trimmed();
        if (!line.isEmpty() && !line.startsWith(QLatin1String("Enter password"))) {
            kept.prepend(line);
        }
    }
    return kept.join(QStringLiteral(" · "));
}

core::Error toolFailed(const Tool &tool, ToolFormat format, const ToolRun &run, const QString &archivePath)
{
    const QString name = QFileInfo(tool.program).fileName();
    if (!run.started) {
        return core::Error{core::ErrorCode::IoError, tr("No se pudo ejecutar %1").arg(name), archivePath, 0};
    }
    if (format == ToolFormat::Rar && !tool.isUnrar
        && (run.output.contains("Unsupported Method") || run.output.contains("Cannot open the file as archive"))) {
        return core::Error{core::ErrorCode::NotSupported,
                           tr("El 7-Zip instalado no descomprime este RAR. Instala el programa unrar."), archivePath, 0};
    }
    return core::Error{core::ErrorCode::Corrupted,
                       tr("%1 no pudo abrir el comprimido: %2").arg(name, lastLines(run.output)), archivePath, 0};
}

/// "2026-12-11 23:16:49,638719951" (unrar) o "2026-12-11 23:16:49.6387199"
/// (7-Zip): hora local, hasta el segundo.
qint64 parseTime(const QString &text)
{
    const QDateTime when = QDateTime::fromString(text.left(19), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    return when.isValid() ? when.toMSecsSinceEpoch() : 0;
}

QString cleanInnerPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1String("./"))) {
        path.remove(0, 2);
    }
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path;
}

QStringList linesOf(const QByteArray &output)
{
    QStringList lines = QString::fromUtf8(output).split(QLatin1Char('\n'));
    for (QString &line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
    }
    return lines;
}

/// La salida de `unrar lt`: por cada entrada, un bloque de líneas
/// "   Clave: valor" que empieza por "Name:".
QList<ArchiveEntry> parseUnrarList(const QByteArray &output)
{
    QList<ArchiveEntry> entries;
    static const QRegularExpression field(QStringLiteral("^\\s*([A-Za-z0-9 ]+?): (.*)$"));
    bool inEntry = false;
    ArchiveEntry current;
    const auto flush = [&] {
        if (inEntry && !current.path.isEmpty()) {
            entries.append(current);
        }
        inEntry = false;
        current = ArchiveEntry();
    };
    for (const QString &line : linesOf(output)) {
        const QRegularExpressionMatch match = field.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        const QString key = match.captured(1).trimmed();
        const QString value = match.captured(2);
        if (key == QLatin1String("Name")) {
            flush();
            inEntry = true;
            current.path = cleanInnerPath(value);
        } else if (!inEntry) {
            continue;   // "Archive:", "Details:"…
        } else if (key == QLatin1String("Type")) {
            current.isDirectory = value.trimmed() == QLatin1String("Directory");
            current.isSymlink = value.contains(QLatin1String("symbolic link"), Qt::CaseInsensitive)
                || value.contains(QLatin1String("junction"), Qt::CaseInsensitive);
        } else if (key == QLatin1String("Target")) {
            current.linkTarget = value;
        } else if (key == QLatin1String("Size")) {
            current.size = value.trimmed().toLongLong();
        } else if (key == QLatin1String("mtime")) {
            current.modifiedMs = parseTime(value.trimmed());
        } else if (key == QLatin1String("Flags")) {
            current.encrypted = value.contains(QLatin1String("encrypted"));
        }
    }
    flush();
    for (ArchiveEntry &entry : entries) {
        if (entry.isDirectory) {
            entry.size = 0;
        }
    }
    return entries;
}

/// La salida de `7z l -slt`: tras la línea "----------", bloques de líneas
/// "Clave = valor" separados por una línea en blanco.
QList<ArchiveEntry> parseSevenZipList(const QByteArray &output)
{
    QList<ArchiveEntry> entries;
    bool started = false;
    bool inEntry = false;
    ArchiveEntry current;
    const auto flush = [&] {
        if (inEntry && !current.path.isEmpty()) {
            if (current.isDirectory) {
                current.size = 0;
            }
            entries.append(current);
        }
        inEntry = false;
        current = ArchiveEntry();
    };
    for (const QString &line : linesOf(output)) {
        if (!started) {
            started = line.startsWith(QLatin1String("----------"));
            continue;
        }
        if (line.isEmpty()) {
            flush();
            continue;
        }
        const qsizetype equals = line.indexOf(QLatin1String(" = "));
        const QString key = equals < 0 ? line.trimmed().remove(QLatin1String(" =")) : line.left(equals);
        const QString value = equals < 0 ? QString() : line.mid(equals + 3);
        if (key == QLatin1String("Path")) {
            flush();
            inEntry = true;
            current.path = cleanInnerPath(value);
        } else if (!inEntry) {
            continue;
        } else if (key == QLatin1String("Folder")) {
            current.isDirectory = current.isDirectory || value == QLatin1String("+");
        } else if (key == QLatin1String("Attributes")) {
            current.isDirectory = current.isDirectory || value.startsWith(QLatin1Char('D'));
        } else if (key == QLatin1String("Size")) {
            current.size = value.toLongLong();
        } else if (key == QLatin1String("Modified")) {
            current.modifiedMs = parseTime(value);
        } else if (key == QLatin1String("Encrypted")) {
            current.encrypted = value == QLatin1String("+");
        } else if (key == QLatin1String("Symbolic Link")) {
            current.isSymlink = !value.isEmpty();
            current.linkTarget = value;
        }
    }
    flush();
    return entries;
}

/// Pasa un archivo o enlace de la carpeta provisional a su sitio. Está en el
/// mismo volumen: es un cambio de nombre, sin copiar datos.
bool moveEntry(const QString &from, const QString &to)
{
#ifdef Q_OS_WIN
    return QFile::rename(from, to);
#else
    // rename() directo: QFile::rename se niega con un enlace cuyo destino aún no existe.
    return std::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0;
#endif
}

} // namespace

bool isInside(const QString &path, const QString &root)
{
    const QString cleanPath = QDir::cleanPath(path);
    const QString cleanRoot = QDir::cleanPath(root);
    return cleanPath == cleanRoot || cleanPath.startsWith(cleanRoot + QLatin1Char('/'));
}

bool passesThroughLink(const QString &path, const QString &root)
{
    QString current = QFileInfo(path).path();
    const QString cleanRoot = QDir::cleanPath(root);
    while (current.size() > cleanRoot.size()) {
        if (QFileInfo(current).isSymLink()) {
            return true;
        }
        current = QFileInfo(current).path();
    }
    return false;
}

ToolFormat toolFormatOf(const QString &archivePath)
{
    QFile file(archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return ToolFormat::None;
    }
    const QByteArray head = file.read(8);
    if (head.startsWith("Rar!\x1a\x07")) {
        return ToolFormat::Rar;
    }
    if (head.startsWith("7z\xbc\xaf\x27\x1c")) {
        return ToolFormat::SevenZip;
    }
    return ToolFormat::None;
}

bool toolAvailable(ToolFormat format)
{
    return findTool(format).valid();
}

void setToolsEnabled(bool enabled)
{
    g_toolsEnabled.store(enabled);
}

core::Error toolMissingError(ToolFormat format, const QString &archivePath)
{
    return core::Error{core::ErrorCode::NotSupported,
                       format == ToolFormat::Rar
                           ? tr("Este RAR está protegido con contraseña. Para abrirlo hace falta tener instalado el "
                                "programa unrar (o 7-Zip).")
                           : tr("Este 7z está protegido con contraseña. Para abrirlo hace falta tener instalado 7-Zip."),
                       archivePath, 0};
}

core::Result<QList<ArchiveEntry>> listWithTool(const QString &archivePath, ToolFormat format, const QString &password,
                                               const tasks::CancelToken &cancel, const Limits &limits)
{
    const Tool tool = findTool(format);
    if (!tool.valid()) {
        return toolMissingError(format, archivePath);
    }
    QStringList arguments;
    if (tool.isUnrar) {
        // lt: lista técnica; -c-: sin comentarios; -cfg-: sin configuración del usuario.
        arguments = {QStringLiteral("lt"), QStringLiteral("-c-"), QStringLiteral("-cfg-")};
#ifdef Q_OS_WIN
        arguments.append(QStringLiteral("-scfr"));   // lo que escribe en una tubería, en UTF-8
#endif
    } else {
        arguments = {QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-sccUTF-8"), QStringLiteral("-bd")};
    }
    arguments += passwordArguments(tool, password);
    arguments.append(QStringLiteral("--"));
    arguments.append(QDir::toNativeSeparators(archivePath));

    const ToolRun run = runTool(tool, arguments, password, true, cancel, {});
    if (run.cancelled) {
        return cancelledError(archivePath);
    }
    if (run.started && (saysWrongPassword(run.output) || (tool.isUnrar && run.exitCode == 11))) {
        return passwordError(archivePath, !password.isEmpty());
    }
    if (!run.started || (run.exitCode != 0 && run.exitCode != 1)) {
        return toolFailed(tool, format, run, archivePath);
    }
    QList<ArchiveEntry> listed = tool.isUnrar ? parseUnrarList(run.output) : parseSevenZipList(run.output);
    if (qint64(listed.size()) > limits.maxEntries) {
        return core::Error{core::ErrorCode::NotSupported,
                           tr("El comprimido tiene más de %1 elementos").arg(limits.maxEntries), archivePath, 0};
    }
    // Sin repetidos, y con las carpetas que el comprimido no lista por separado.
    QList<ArchiveEntry> entries;
    QSet<QString> seen;
    QSet<QString> folders;
    for (const ArchiveEntry &item : std::as_const(listed)) {
        for (qsizetype slash = item.path.indexOf(QLatin1Char('/')); slash > 0;
             slash = item.path.indexOf(QLatin1Char('/'), slash + 1)) {
            folders.insert(item.path.left(slash));
        }
        if (!seen.contains(item.path)) {
            seen.insert(item.path);
            entries.append(item);
        }
    }
    for (const QString &folder : std::as_const(folders)) {
        if (!seen.contains(folder)) {
            ArchiveEntry implicit;
            implicit.path = folder;
            implicit.isDirectory = true;
            entries.append(implicit);
        }
    }
    return entries;
}

core::Result<ExtractResult> extractWithTool(const QString &archivePath, ToolFormat format, const QString &root,
                                            const ExtractOptions &options, const QString &password,
                                            const tasks::CancelToken &cancel, const ProgressCallback &progress)
{
    const Tool tool = findTool(format);
    if (!tool.valid()) {
        return toolMissingError(format, archivePath);
    }
    const auto wanted = [&](const QString &path) {
        if (options.only.isEmpty()) {
            return true;
        }
        for (const QString &only : options.only) {
            if (path == only || path.startsWith(only + QLatin1Char('/'))) {
                return true;
            }
        }
        return false;
    };

    // 1. La lista primero: confirma la contraseña cuando hasta los nombres
    //    están cifrados, dice si hace falta y cuánto se va a escribir (los
    //    topes contra bombas se comprueban antes de extraer nada).
    const core::Result<QList<ArchiveEntry>> listed = listWithTool(archivePath, format, password, cancel, options.limits);
    if (!listed.ok()) {
        return listed.error();
    }
    qint64 totalBytes = 0;
    bool anyEncrypted = false;
    for (const ArchiveEntry &entry : listed.value()) {
        if (wanted(entry.path)) {
            totalBytes += entry.size;
            anyEncrypted = anyEncrypted || entry.encrypted;
        }
    }
    if (anyEncrypted && password.isEmpty()) {
        return passwordError(archivePath, false);
    }
    if (totalBytes > options.limits.maxTotalBytes) {
        return core::Error{core::ErrorCode::NoSpace,
                           tr("Lo extraído pasaría de %1 bytes: se detuvo (posible bomba de descompresión)")
                               .arg(options.limits.maxTotalBytes),
                           archivePath, 0};
    }
    const qint64 archiveSize = std::max<qint64>(1, QFileInfo(archivePath).size());
    if (totalBytes > options.limits.ratioCheckFromBytes && totalBytes / archiveSize > options.limits.maxRatio) {
        return core::Error{core::ErrorCode::NoSpace,
                           tr("Lo extraído es más de %1 veces mayor que el comprimido: se detuvo "
                              "(posible bomba de descompresión)")
                               .arg(options.limits.maxRatio),
                           archivePath, 0};
    }

    // 2. El programa escribe en una carpeta provisional dentro del destino
    //    (mismo volumen): lo que él haga con rutas raras o enlaces no toca
    //    nada de lo que ya había.
    QTemporaryDir staging(root + QStringLiteral("/.eu-extrayendo-XXXXXX"));
    if (!staging.isValid()) {
        return core::Error{core::ErrorCode::PermissionDenied, tr("No se puede escribir en la carpeta de destino"), root, 0};
    }
    // Solo lo pedido, si se puede decir sin ambigüedad ("@x" sería para el
    // programa una lista de nombres). Lo que saque de más se descarta luego.
    QStringList filters;
    bool filterable = true;
    for (const QString &only : options.only) {
        filterable = filterable && !only.startsWith(QLatin1Char('@')) && !only.startsWith(QLatin1Char('-'));
    }
    if (filterable) {
        for (const QString &only : options.only) {
            filters.append(only);
            if (tool.isUnrar) {
                filters.append(only + QStringLiteral("/*"));   // si es una carpeta, con lo de dentro
            }
        }
    }
    QStringList arguments;
    if (tool.isUnrar) {
        arguments = {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o+"), QStringLiteral("-c-"),
                     QStringLiteral("-cfg-")};
        arguments += passwordArguments(tool, password);
        arguments.append(QStringLiteral("--"));
        arguments.append(QDir::toNativeSeparators(archivePath));
        arguments += filters;
        arguments.append(QDir::toNativeSeparators(staging.path()) + QDir::separator());
    } else {
        arguments = {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-aoa"), QStringLiteral("-bsp1"),
                     QStringLiteral("-sccUTF-8"), QStringLiteral("-o") + QDir::toNativeSeparators(staging.path())};
        arguments += passwordArguments(tool, password);
        arguments.append(QStringLiteral("--"));
        arguments.append(QDir::toNativeSeparators(archivePath));
        arguments += filters;
    }
    // El avance: los dos programas van escribiendo el porcentaje del total.
    static const QRegularExpression percent(QStringLiteral("(\\d{1,3})%"));
    const auto onChunk = [&](const QByteArray &chunk) {
        if (!progress) {
            return;
        }
        int last = -1;
        QRegularExpressionMatchIterator it = percent.globalMatch(QString::fromLatin1(chunk));
        while (it.hasNext()) {
            last = it.next().captured(1).toInt();
        }
        if (last >= 0 && last <= 100) {
            progress(totalBytes / 100 * last);
        }
    };
    const ToolRun run = runTool(tool, arguments, password, false, cancel, onChunk);
    if (run.cancelled) {
        return cancelledError(archivePath);
    }
    if (run.started && (saysWrongPassword(run.output) || (tool.isUnrar && run.exitCode == 11))) {
        return passwordError(archivePath, !password.isEmpty());
    }
    // 0: bien; 1: avisos; 10 (unrar): nada coincidía con lo pedido.
    const bool fine = run.started
        && (run.exitCode == 0 || run.exitCode == 1 || (tool.isUnrar && run.exitCode == 10));
    if (!fine) {
        return toolFailed(tool, format, run, archivePath);
    }

    // 3. De la carpeta provisional al destino, con las reglas de siempre:
    //    nada fuera del destino, nada a través de enlaces, nada sobrescrito.
    ExtractResult result;
    const auto skip = [&](const QString &path, const QString &why) {
        result.skipped.append(QStringLiteral("%1: %2").arg(path, why));
    };
    bool stopped = false;
    const std::function<void(const QString &, const QString &)> moveIn = [&](const QString &folder,
                                                                              const QString &prefix) {
        const QFileInfoList children = QDir(folder).entryInfoList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &child : children) {
            if (stopped || cancel.isCancelled()) {
                stopped = true;
                return;
            }
            const QString raw = prefix + child.fileName();
            const bool isLink = child.isSymLink();
            const bool isFolder = child.isDir() && !isLink;
            // Una carpeta se mira siempre por dentro: puede que solo se haya
            // pedido algo de lo que contiene.
            const auto descend = [&] {
                if (isFolder) {
                    moveIn(child.absoluteFilePath(), raw + QLatin1Char('/'));
                }
            };
            if (!wanted(raw)) {
                descend();
                continue;
            }
            QString relative = raw;
            if (!options.stripPrefix.isEmpty()) {
                if (!raw.startsWith(options.stripPrefix + QLatin1Char('/'))) {
                    descend();
                    continue;   // la propia carpeta que se quita, o algo de fuera de ella
                }
                relative = raw.mid(options.stripPrefix.size() + 1);
            }
            const QString safe = safeRelativePath(relative);
            const QString target = root + QLatin1Char('/') + safe;
            if (safe.isEmpty() || !isInside(target, root) || passesThroughLink(target, root)) {
                skip(raw, tr("su ruta sale de la carpeta de destino"));
                continue;
            }
            if (!isLink && !isFolder && !child.isFile()) {
                skip(raw, tr("no es un archivo, carpeta ni enlace"));
                continue;
            }
            const QFileInfo existing(target);
            if (isFolder && existing.isDir() && !existing.isSymLink()) {
                descend();   // la carpeta ya está: se sigue con lo de dentro
                continue;
            }
            if (existing.exists() || existing.isSymLink()) {
                skip(raw, tr("ya existe en el destino (no se sobrescribe)"));
                continue;
            }
            if (isFolder) {
                if (QDir().mkpath(target)) {
                    ++result.folders;
                    descend();
                } else {
                    skip(raw, tr("no se pudo crear la carpeta"));
                }
                continue;
            }
            if (isLink) {
                // Un enlace solo si apunta a algo de dentro del destino.
                const QString link = child.readSymLink();
                const QString resolved = QDir::cleanPath(QFileInfo(target).path() + QLatin1Char('/') + link);
                if (link.isEmpty() || QDir::isAbsolutePath(link) || link.contains(QLatin1Char('\\'))
                    || !isInside(resolved, root)) {
                    skip(raw, tr("es un enlace que apunta fuera de la carpeta de destino"));
                    continue;
                }
            }
            QDir().mkpath(QFileInfo(target).path());
            const qint64 size = isLink ? 0 : child.size();
            if (!moveEntry(child.absoluteFilePath(), target)) {
                skip(raw, tr("no se pudo escribir en el destino"));
                continue;
            }
            if (!isLink) {
                // Como al extraer con libarchive: del usuario y con permisos
                // normales, no los que traiga el comprimido.
                QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup
                                                  | QFileDevice::ReadOther);
            }
            ++result.files;
            result.bytes += size;
        }
    };
    moveIn(staging.path(), QString());
    if (stopped) {
        return cancelledError(archivePath);   // lo ya pasado al destino se queda
    }
    if (progress) {
        progress(result.bytes);
    }
    return result;
}

} // namespace eu::archive::detail

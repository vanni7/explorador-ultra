// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "eu/fs/Volumes.h"
#include "eu/fs/Entry.h"
#include "eu/index/Index.h"
#include "eu/search/Searcher.h"
#include "eu/ui/Locations.h"
#include "eu/ui/DirectoryModel.h"
#include "eu/ui/FileClipboard.h"

#include <QStringList>
#include <QWidget>

#include <optional>
#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QStackedLayout;
class QAbstractItemView;
class QTreeView;

namespace eu::fs {
class DirectoryWatcher;
}

namespace eu::thumbs {
class ThumbnailService;
}

namespace eu::ui {

class InlinePlayer;
class MillerView;
class ThumbnailView;

class SearchResultsModel;
class VolumesView;

/// Carpeta superior de una ruta, o cadena vacía si ya es una raíz.
/// Es un cálculo sobre el texto: no toca el disco.
QString parentPathOf(const QString &path);

/// Un explorador: la vista detallada de una carpeta con su historial de
/// navegación. Cada pestaña contiene uno.
class BrowserPane : public QWidget
{
    Q_OBJECT

public:
    BrowserPane(tasks::Scheduler &scheduler, fs::DirectoryWatcher &watcher, QWidget *parent = nullptr);
    ~BrowserPane() override;

    /// Carpeta que se está viendo, o volumesLocation() si la pestaña muestra
    /// la lista de unidades.
    QString currentPath() const { return m_location; }
    /// true si la pestaña muestra la lista de unidades en vez de una carpeta.
    bool showsVolumes() const;
    VolumesView *volumesView() const { return m_volumesView; }
    /// De dónde sale la lista de unidades (por defecto, del sistema). Se llama
    /// en un hilo de trabajo. Las pruebas ponen aquí unidades inventadas.
    void setVolumeSource(std::function<QList<fs::Volume>()> source);
    void setSizeUnits(core::SizeUnits units);
    /// Pone el foco del teclado en la lista que esté a la vista.
    void focusContent();

    /// true si la pestaña muestra los resultados de una búsqueda.
    bool showsSearch() const;
    /// Se está viendo el interior de un archivo comprimido (SPEC §15): se
    /// navega y se extrae, pero no se modifica.
    bool showsArchive() const;
    /// true si muestra una carpeta del disco (ni unidades ni resultados).
    bool showsFolder() const { return !showsVolumes() && !showsSearch(); }
    enum class SearchState {
        Idle,       ///< No hay búsqueda.
        Running,
        Paused,
        Finished,   ///< Recorrió todo (o llegó al tope de resultados).
        Stopped,    ///< El usuario la detuvo: los resultados están incompletos.
        Invalid,    ///< La consulta tiene un error de sintaxis.
    };
    SearchState searchState() const { return m_searchState; }
    const search::SearchProgress &searchProgress() const { return m_searchProgress; }
    SearchResultsModel *resultsModel() const { return m_resultsModel; }
    QTreeView *resultsView() const { return m_resultsView; }
    /// Los mismos resultados en miniaturas (comparten la selección con la lista).
    ThumbnailView *resultsThumbnailView() const { return m_resultsThumbView; }
    /// La vista de resultados que se ve: las miniaturas si la pestaña está en
    /// vista Miniaturas; si no (Detalles o Columnas), la lista de detalle.
    QAbstractItemView *resultsFileView() const;
    /// Da el índice completo que cubre una carpeta, si lo hay. Con esto las
    /// búsquedas que el índice puede contestar salen de él, al instante.
    using IndexResolver = std::function<std::optional<index::Index>(const QString &)>;
    void setIndexResolver(IndexResolver resolver) { m_indexResolver = std::move(resolver); }
    /// Da, para las carpetas de una búsqueda, cómo consultar el texto ya
    /// guardado de sus documentos (índice de contenido). Opcional.
    using ContentCacheResolver =
        std::function<std::function<std::unique_ptr<search::ContentCache>()>(const QStringList &)>;
    void setContentCacheResolver(ContentCacheResolver resolver) { m_contentCacheResolver = std::move(resolver); }
    /// Etiquetas: se ven en la lista y sirven para buscar (tag:).
    void setTagStore(std::shared_ptr<tags::TagStore> store);
    /// true si los resultados a la vista salieron del índice y no se han
    /// comprobado en el disco.
    bool searchFromIndex() const { return m_searchFromIndex; }

    /// Dónde busca la búsqueda a la vista, dicho para una persona
    /// ("/home/ana", "todas las unidades"…).
    QString searchWhere() const;
    /// Texto de la franja que hay sobre los resultados.
    QString searchInfo() const;

    /// Cuántos elementos hay seleccionados en la lista que está a la vista.
    int selectedCount() const;
    void selectAll();
    DirectoryModel *model() const { return m_model; }
    QTreeView *view() const { return m_view; }

    /// Cómo se ve el contenido de una carpeta (SPEC §5.3). Las vistas
    /// comparten la selección: al cambiar se conservan la carpeta y lo
    /// seleccionado. Dentro de un comprimido, las columnas se ven como detalles.
    enum class ViewMode { Details, Thumbnails, Columns };
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const { return m_viewMode; }
    /// Orden de la carpeta (vale para todas las vistas: comparten el modelo).
    void sortBy(Column column, Qt::SortOrder order);
    Column sortColumn() const;
    Qt::SortOrder sortOrder() const;
    ThumbnailView *thumbnailView() const { return m_thumbView; }
    MillerView *millerView() const { return m_millerView; }
    /// La vista de archivos que se usa ahora (detallada, miniaturas o la
    /// columna de la carpeta actual en las columnas Miller).
    QAbstractItemView *fileView() const;
    void setThumbnailService(thumbs::ThumbnailService *service);

    /// El elemento que tiene el cursor (en la carpeta o en unos resultados),
    /// para el panel de previsualización. `valid` es false si no hay ninguno.
    struct CurrentItem
    {
        bool valid = false;
        QString path;
        fs::Entry entry;
        QString typeText;
        int selectedCount = 0;
    };
    CurrentItem currentItem() const;
    void setThumbnailSize(int size);
    /// Iconos de la vista detallada, de las columnas y de los resultados (Preferencias).
    void setListIconSize(int size);
    void setInlinePlayer(InlinePlayer *player);
    void setInlinePlaybackEnabled(bool enabled);

    /// Pestaña fijada (SPEC §5.7): va delante y la ✕ no la cierra.
    bool isPinned() const { return m_pinned; }
    void setPinned(bool pinned) { m_pinned = pinned; }
    /// Pestaña bloqueada (SPEC §5.7): su carpeta no cambia; ir a otro sitio
    /// desde ella (entrar en una carpeta, subir, buscar…) pide abrir otra
    /// pestaña (openInNewTabRequested).
    bool isLocked() const { return m_locked; }
    void setLocked(bool locked) { m_locked = locked; }
    /// Anchos y orden de las columnas de la vista detallada (para la sesión).
    QByteArray detailsHeaderState() const;
    void restoreDetailsHeaderState(const QByteArray &state);

    bool canGoBack() const { return !m_backHistory.isEmpty(); }
    bool canGoForward() const { return !m_forwardHistory.isEmpty(); }
    /// Desde la raíz de una unidad se sube a la lista de unidades.
    bool canGoUp() const { return !currentPath().isEmpty() && !showsVolumes(); }

    /// Rutas completas de lo seleccionado.
    QStringList selectedPaths() const;
    /// Texto para la barra de estado: cuántos elementos, cuántos seleccionados…
    QString statusText() const;

    /// Selecciona estos nombres en cuanto estén a la vista (por ejemplo, lo
    /// recién copiado). Si aún no aparecen, vuelve a leer la carpeta. Con
    /// `editFirst`, además deja el primero listo para escribirle un nombre.
    void selectWhenAvailable(const QStringList &names, bool editFirst = false);
    /// Un nombre que todavía no existe en la carpeta: "Nueva carpeta",
    /// "Nueva carpeta (2)"… Se calcula con lo que hay a la vista, sin tocar el disco.
    QString unusedName(const QString &wanted) const;

    bool isFilterVisible() const;
    QLineEdit *filterEdit() const { return m_filterEdit; }
    /// Mensaje de la barra de filtro: recuento, error de sintaxis o aviso.
    QString filterMessage() const;

    /// Regla para decidir qué hace soltar archivos sin pulsar ninguna tecla:
    /// la función recibe (origen, carpeta de destino) y devuelve true si debe
    /// moverse. Sin regla, se copia (lo que nunca quita nada del origen).
    void setMoveByDefaultRule(MoveByDefaultRule rule);

public slots:
    void navigateTo(const QString &path);
    void goBack();
    void goForward();
    void goUp();
    void refresh();
    void setShowHidden(bool show);
    void setFolderSizesEnabled(bool enabled);
    /// Abre lo seleccionado: entra en la carpeta o lanza el archivo con su programa.
    void openSelection();
    /// Empieza a renombrar el elemento actual escribiendo sobre su nombre.
    void startRename();
    /// Muestra la barra de filtro de esta carpeta y pone el cursor en ella.
    void showFilter();
    /// Quita el filtro y oculta la barra.
    void hideFilter();
    /// Busca en la carpeta actual y sus subcarpetas; los resultados ocupan la
    /// pestaña como una ubicación más (se vuelve con Atrás).
    void search(const QString &queryText);
    /// Lanza una búsqueda con su alcance y sus opciones.
    void search(const eu::ui::SearchSpec &spec);
    void setSearchPaused(bool paused);
    void stopSearch();
    /// Repite la búsqueda a la vista recorriendo el disco, sin usar el índice.
    void verifySearchOnDisk();
    /// Va a la carpeta del resultado seleccionado y lo deja seleccionado.
    void openContainingFolder();
    /// Una operación de archivos terminó: la carpeta se vuelve a leer; de los
    /// resultados de una búsqueda se quitan los que ya no existen.
    void contentMayHaveChanged();

signals:
    void pathChanged(const QString &path);
    void historyChanged();
    void statusChanged();
    /// No se pudo abrir un archivo con el programa asociado.
    void openFailed(const QString &path);
    /// El usuario escribió un nombre nuevo para un elemento.
    void renameRequested(const QString &path, const QString &newName);
    /// F2 con varios seleccionados: renombrado masivo.
    void bulkRenameRequested();
    /// Clic derecho (o tecla de menú) sobre la lista. `globalPosition` es
    /// dónde mostrar el menú.
    void contextMenuRequested(const QPoint &globalPosition);
    /// Se soltaron archivos (de esta u otra aplicación) sobre `destination`.
    void filesDropped(const QStringList &paths, const QString &destination, bool move);
    /// Cambió el elemento con el cursor o lo seleccionado.
    void currentItemChanged();
    /// Pestaña bloqueada: quiere ir a `path` (con `nameToSelect` seleccionado) en otra pestaña.
    void openInNewTabRequested(const QString &path, const QString &nameToSelect);
    /// Ctrl + rueda sobre las miniaturas: `steps` pasos más grandes (o más
    /// pequeñas, si es negativo). El tamaño es de la ventana, no de la pestaña.
    void thumbnailZoomRequested(int steps);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void changePath(const QString &path, const QString &nameToSelect);
    /// Si la pestaña está bloqueada y `path` es otro sitio, pide abrirlo en
    /// otra pestaña y devuelve true (quien llama no debe hacer nada más).
    bool redirectIfLocked(const QString &path, const QString &nameToSelect);
    /// Lo que se pone a la vista para enseñar una carpeta (la vista, o el
    /// conjunto de columnas Miller).
    QWidget *filesPage() const;
    /// Columnas Miller: a la derecha, el contenido de la carpeta con el cursor.
    void updateMillerChild();
    void onActivated(const QModelIndex &index);
    /// Saca a una carpeta temporal un archivo de dentro de un comprimido y lo
    /// abre con su programa.
    void openInsideArchive(const QString &location);
    bool m_askingPassword = false;   ///< Ya hay a la vista un cuadro de contraseña de este panel.
    void onModelStateChanged(DirectoryModel::State state);
    void rememberSelection();
    void restoreSelection();
    bool applyPendingSelection();
    /// Filas seleccionadas de la carpeta, en orden (rápido con miles).
    QList<int> selectedRowNumbers() const;
    /// Selecciona esas filas (ordenadas) de una vez, por tramos.
    void selectRows(const QList<int> &sortedRows, bool clearFirst);
    /// La columna Nombre ocupa lo que dejan las demás, pero nunca menos de un
    /// ancho legible (si no cabe, aparece la barra horizontal).
    void fitNameColumn();
    void onEditingFinished();
    void applyFilterText(const QString &text);
    void updateFilterInfo();
    void reloadVolumes();
    void startSearch();
    void cancelSearch();
    void onSearchHits(quint64 generation, std::vector<search::Hit> hits, const search::SearchProgress &progress);
    void onSearchSource(quint64 generation, bool fromIndex);
    void onSearchFinished(quint64 generation, const search::SearchSummary &summary);
    void onResultActivated(const QModelIndex &index);
    /// Pone a la vista la lista o las miniaturas de los resultados, según la
    /// vista de la pestaña.
    void showResultsInViewMode();
    void updateSearchInfo();
    /// Mide en segundo plano las carpetas seleccionadas cuyo tamaño aún no se
    /// conoce, para que la barra de estado dé el peso de toda la selección.
    void measureSelectedFolders();
    void forgetSelectionSizes();

    tasks::Scheduler &m_scheduler;
    QString m_location;   ///< Lo que muestra la pestaña: una carpeta o volumesLocation().
    DirectoryModel *m_model = nullptr;
    fs::DirectoryWatcher &m_watcher;
    QTreeView *m_view = nullptr;
    ThumbnailView *m_thumbView = nullptr;
    MillerView *m_millerView = nullptr;
    ViewMode m_viewMode = ViewMode::Details;
    bool m_selectFirstWhenLoaded = false;   ///< Al entrar con → en las columnas: el primero.
    bool m_pinned = false;
    bool m_locked = false;
    QStackedLayout *m_stack = nullptr;
    QWidget *m_messagePage = nullptr;
    QLabel *m_messageLabel = nullptr;
    QPushButton *m_retryButton = nullptr;

    // Lista de unidades (ubicación "Unidades").
    VolumesView *m_volumesView = nullptr;
    std::function<QList<fs::Volume>()> m_volumeSource;
    QTimer m_volumesTimer;            ///< Mantiene al día el espacio libre mientras se ve la lista.
    bool m_volumesLoading = false;
    QString m_volumeToSelect;         ///< Unidad que se selecciona al llegar la lista.

    // Resultados de búsqueda (ubicación "buscar:").
    QWidget *m_searchPage = nullptr;
    QTreeView *m_resultsView = nullptr;
    ThumbnailView *m_resultsThumbView = nullptr;
    QStackedLayout *m_resultsStack = nullptr;
    SearchResultsModel *m_resultsModel = nullptr;
    QLabel *m_searchInfo = nullptr;
    QPushButton *m_searchPauseButton = nullptr;
    QPushButton *m_searchStopButton = nullptr;
    QPushButton *m_searchAgainButton = nullptr;
    QPushButton *m_searchVerifyButton = nullptr;
    IndexResolver m_indexResolver;
    ContentCacheResolver m_contentCacheResolver;
    std::shared_ptr<tags::TagStore> m_tagStore;
    bool m_searchFromIndex = false;
    bool m_searchForceDisk = false;   ///< La próxima búsqueda no usa el índice.
    tasks::TaskHandle m_searchTask;
    std::shared_ptr<search::PauseGate> m_searchGate;
    quint64 m_searchGeneration = 0;   ///< Lo que llegue de una búsqueda anterior se descarta.
    SearchState m_searchState = SearchState::Idle;
    search::SearchProgress m_searchProgress;
    bool m_searchTruncated = false;
    bool m_searchReadsContent = false;   ///< La búsqueda en curso abre archivos.
    QString m_searchError;

    // Barra de filtro local (SPEC §6.6).
    QWidget *m_filterBar = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QLabel *m_filterInfo = nullptr;
    QString m_filterProblem;   ///< Error de sintaxis o aviso del filtro escrito.

    // Tamaño de las carpetas seleccionadas (ruta → acumulado; `finished` si es definitivo).
    QHash<QString, DirectoryModel::FolderSize> m_selectionSizes;
    tasks::TaskHandle m_selectionSizeTask;
    QTimer m_selectionSizeTimer;   ///< Espera a que la selección se calme antes de medir.
    quint64 m_selectionSizeGeneration = 0;

    QStringList m_backHistory;
    QStringList m_forwardHistory;
    QString m_watchedPath;

    // Selección que se restaura cuando el modelo sustituye su contenido.
    QStringList m_selectedNames;
    QString m_currentName;

    // Nombres que hay que seleccionar cuando aparezcan (selectWhenAvailable).
    QStringList m_pendingNames;
    bool m_pendingEdit = false;
    int m_pendingAttempts = 0;

    // Mientras el usuario escribe un nombre no se sustituye el contenido de
    // la vista: se perdería lo que lleva escrito. El refresco se hace al acabar.
    bool m_editing = false;
    bool m_refreshDeferred = false;
};

} // namespace eu::ui

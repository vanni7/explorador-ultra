// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "eu/fs/DirectoryWatcher.h"
#include "eu/fs/DeviceMap.h"
#include "eu/fs/Volumes.h"
#include "eu/index/ContentIndexService.h"
#include "eu/ui/TransfersPanel.h"
#include "eu/index/IndexService.h"
#include "eu/tags/TagStore.h"
#include "eu/thumbs/ThumbnailService.h"
#include "eu/journal/Journal.h"
#include "eu/tasks/Scheduler.h"
#include "eu/ui/BrowserPane.h"
#include "eu/ui/FileActions.h"
#include "eu/ui/Locations.h"

#include <QHash>
#include <QSet>
#include <QMainWindow>
#include <QTimer>

#include <functional>
#include <memory>

class QAction;
class QDockWidget;
class QLabel;
class QMenu;
class QLineEdit;
class QProgressBar;
class QToolButton;
class QSplitter;
class QTabWidget;

namespace eu::ui {

class BrowserPane;
class PathBar;
class Sidebar;
class InlinePlayer;
class PreviewPanel;
class TrashDialog;

/// Ventana principal: barra superior, panel de lugares y pestañas de exploración.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    /// La ✕ de una pestaña: si muestra una búsqueda, sale de ella; si no,
    /// cierra la pestaña (y la ventana, si era la última).
    void closeTab(int index);
    /// `journal` es el historial de operaciones. Si es nulo (no se pudo abrir),
    /// la ventana sirve para navegar pero no modifica archivos.
    explicit MainWindow(tasks::Scheduler &scheduler, std::shared_ptr<journal::Journal> journal = nullptr,
                        QWidget *parent = nullptr);
    ~MainWindow() override;

    /// Abre una pestaña nueva en `path` (en el panel activo) y la deja activa.
    BrowserPane *openTab(const QString &path);
    /// La pestaña a la vista del panel activo.
    BrowserPane *currentPane() const;
    /// Doble panel (SPEC §5.3): el centro dividido en dos grupos de pestañas
    /// independientes, cada uno con su ruta, vista e historial. El activo es
    /// el que tiene el foco (F6 pasa al otro); lo demás de la ventana (ruta,
    /// árbol, buscador, vista previa) sigue al activo.
    void setDualPane(bool on);
    bool isDualPane() const { return m_rightTabs != nullptr; }
    void switchPane();
    /// La pestaña a la vista del otro panel; nullptr sin doble panel.
    BrowserPane *otherPane() const;
    /// Todas las pestañas de los dos paneles.
    QList<BrowserPane *> allPanes() const;
    /// Pestañas fijadas y bloqueadas (SPEC §5.7).
    void setTabPinned(BrowserPane *pane, bool pinned);
    void setTabLocked(BrowserPane *pane, bool locked);
    /// Vuelve a abrir la última pestaña cerrada (Ctrl+Mayús+T).
    void reopenClosedTab();
    int closedTabCount() const { return int(m_closedTabs.size()); }
    Sidebar *sidebar() const { return m_sidebar; }
    /// Buscador de la barra superior.
    QLineEdit *searchEdit() const { return m_searchEdit; }
    int tabCount() const;

    /// Los índices de búsqueda de esta ventana.
    index::IndexService *indexService() const { return m_indexService; }
    index::ContentIndexService *contentIndexService() const { return m_contentIndexService; }
    TransfersPanel *transfersPanel() const { return m_transfersPanel; }
    /// Para pruebas: responde a los choques de nombre en vez de la ventana.
    void setCollisionAnswerForTesting(ops::CollisionAsker asker) { m_testCollisionAnswer = std::move(asker); }
    /// Empieza a mantener los índices guardados en la configuración. Si
    /// `mayAsk` y aún no se ha preguntado, muestra el asistente que propone
    /// qué unidades indexar (SPEC §1).
    void startIndexing(bool mayAsk);
    /// Abre la ventana "Índice de búsqueda".
    void showIndexDialog();
    void showContentIndexDialog();
    /// Abre "Renombrar varios" con lo seleccionado (o la carpeta entera).
    void showBulkRename();
    /// Abre "Organizar" sobre la carpeta a la vista.
    void showOrganize();
    /// Abre "Buscar duplicados" sobre la carpeta a la vista.
    void showDuplicates();
    /// Comparar y sincronizar (SPEC §16); con doble panel, las carpetas de los dos.
    void showSync();
    /// Preferencias: apariencia, atajos y configuración (SPEC §5.2, §18, §20).
    void showPreferences();
    /// Ctrl+P: imprimir el archivo con el cursor, con vista previa (SPEC §19).
    void printCurrent();
    /// Las acciones de los menús, cuyos atajos se pueden cambiar.
    QList<QAction *> customizableActions() const;
    /// Abre "Imágenes parecidas" sobre la carpeta a la vista.
    void showSimilarImages();
    /// Ventana de etiquetas: administrar y revisar huérfanas.
    void showTags();
    std::shared_ptr<tags::TagStore> tagStore() const { return m_tagStore; }
    /// Pone o quita una etiqueta a unos archivos y repinta las listas.
    void setTag(const QStringList &paths, qint64 tagId, bool on);
    void setSimilarDriverForTesting(std::function<bool(class SimilarImagesDialog &)> driver)
    {
        m_similarDriver = std::move(driver);
    }
    void setSyncDriverForTesting(std::function<void(class SyncDialog &)> driver) { m_syncDriver = std::move(driver); }
    void setPrintDriverForTesting(std::function<void(const QString &, int)> driver) { m_printDriver = std::move(driver); }
    void setPreferencesDriverForTesting(std::function<void(class PreferencesDialog &)> driver)
    {
        m_preferencesDriver = std::move(driver);
    }
    void setDuplicatesDriverForTesting(std::function<bool(class DuplicatesDialog &)> driver)
    {
        m_duplicatesDriver = std::move(driver);
    }
    void setOrganizeDriverForTesting(std::function<bool(class OrganizeDialog &)> driver)
    {
        m_organizeDriver = std::move(driver);
    }
    /// Para pruebas: en vez de esperar al usuario, se llama con la ventana ya
    /// abierta y decide si se acepta.
    void setBulkRenameDriverForTesting(std::function<bool(class BulkRenameDialog &)> driver)
    {
        m_bulkRenameDriver = std::move(driver);
    }

    /// Miniaturas: la caché y quien las genera, comunes a todas las pestañas.
    thumbs::ThumbnailService *thumbnailService() const { return m_thumbnailService; }
    /// Panel derecho de previsualización y metadatos.
    PreviewPanel *previewPanel() const { return m_previewPanel; }
    void setPreviewVisible(bool visible);
    /// El reproductor de las miniaturas (uno por ventana).
    InlinePlayer *inlinePlayer() const { return m_inlinePlayer; }

    /// Vista de la pestaña activa (y de las que se abran después).
    void setViewMode(BrowserPane::ViewMode mode);
    void setThumbnailSize(int size);
    int thumbnailSize() const { return m_thumbnailSize; }
    /// `steps` pasos más grandes (positivo) o más pequeñas: Ctrl + rueda,
    /// Ctrl + más y Ctrl + menos.
    void zoomThumbnails(int steps);

    /// Opciones del buscador; son las del botón "Opciones" que tiene al lado.
    void setSearchScope(SearchScope scope);
    SearchScope searchScope() const { return m_searchScope; }
    void setSearchInContent(bool inContent);
    void setSearchCaseSensitive(bool caseSensitive);
    /// Unidades para el alcance "las unidades que elija" (puntos de montaje).
    /// Últimas búsquedas lanzadas, la más reciente primero.
    QStringList recentSearches() const { return m_recentSearches; }
    void setChosenSearchVolumes(const QStringList &roots) { m_chosenVolumes = roots; }
    /// Sustituye la lista de unidades que usa el buscador. Para las pruebas,
    /// que no deben recorrer los discos reales del equipo.
    void setSearchVolumeSource(std::function<QList<fs::Volume>()> source) { m_searchVolumeSource = std::move(source); }

    /// Restaura pestañas y geometría de la sesión anterior. Si no hay sesión
    /// guardada, abre la carpeta personal.
    void restoreSession();
    /// Lee las preferencias guardadas (vista, ocultos, unidades de tamaño…)
    /// sin abrir pestañas. restoreSession() ya lo hace; hay que llamarlo
    /// cuando la ventana se abre directamente en una carpeta.
    void loadPreferences();

    FileActions *fileActions() const { return m_actions; }

    /// Sustituye la pregunta de confirmación de la eliminación permanente.
    /// Recibe las rutas y devuelve true para eliminar. Lo usan las pruebas,
    /// que no pueden contestar a un cuadro de diálogo.
    void setDeleteConfirmation(std::function<bool(const QStringList &)> confirmation);

    /// Qué hacer con las operaciones que quedaron a medias (SPEC §9).
    enum class RecoveryChoice {
        Revert,   ///< Deshacer lo que alcanzaron a hacer.
        Discard,  ///< Dejar lo hecho y limpiar los archivos a medio escribir.
        Resume,   ///< Copiar y mover: terminar lo que faltaba.
        Later,    ///< No tocar nada; se volverá a preguntar en el próximo arranque.
    };
    /// Sustituye el diálogo de recuperación (para las pruebas).
    void setRecoveryChoice(std::function<RecoveryChoice(const QList<journal::Operation> &)> choice);
    /// Revisa el historial en segundo plano y, si hay operaciones a medias,
    /// pregunta qué hacer. Solo debe llamarlo la instancia que es dueña del
    /// historial: otra instancia en marcha tendría operaciones "en curso" legítimas.
    void checkInterruptedOperations();
    /// Extrae del comprimido (lo seleccionado dentro de él, o todo) junto al
    /// comprimido: en una carpeta nueva con su nombre, o en la misma carpeta
    /// (sin sobrescribir lo que ya exista).
    void extractArchive(const QString &archivePath, const QStringList &innerPaths, const QString &innerFolder,
                        bool intoNewFolder = true);
    /// Extrae varios comprimidos completos, cada uno junto a sí mismo: en una
    /// carpeta nueva con su nombre, o en su misma carpeta (sin sobrescribir).
    /// Cada uno es una tarea en Transferencias; al terminar todos se informa
    /// una sola vez.
    void extractArchives(const QStringList &archivePaths, bool intoNewFolders = true);

public slots:
    // Acciones sobre la pestaña activa (las mismas del menú y los atajos).
    void newFolder();
    void newFile();
    void renameSelection();
    void copySelection();
    void cutSelection();
    void paste();
    /// Pega lo que hay en el portapapeles dentro de `destination`.
    void pasteInto(const QString &destination);
    void trashSelection();
    void deleteSelectionPermanently();
    void undo();
    /// Abre (o trae al frente) la ventana de la papelera.
    eu::ui::TrashDialog *showTrash();

signals:
    /// Lo que se le comunica al usuario al terminar una acción (texto de la
    /// barra de estado o del aviso de error).
    void actionReported(const QString &message, bool isError);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void createActions();
    void createToolBar();
    void duplicateCurrentTab();
    void onCurrentTabChanged();
    void updateNavigationActions();
    void updateStatus();
    void updateTabTitle(BrowserPane *pane);
    QTabWidget *makeTabGroup();
    /// Un grupo de pestañas con su franja de «panel activo» encima.
    QWidget *boxFor(QTabWidget *group, QWidget **mark);
    QTabWidget *groupOf(const BrowserPane *pane) const;
    BrowserPane *openTabIn(QTabWidget *group, const QString &path, bool activate);
    void closeTabIn(QTabWidget *group, int index);
    void setActiveGroup(QTabWidget *group);
    void updatePaneMarks();
    /// Copia o mueve lo seleccionado a la carpeta del otro panel.
    void sendSelectionToOtherPane(bool move);
    struct ClosedTab
    {
        QString path;
        BrowserPane::ViewMode mode = BrowserPane::ViewMode::Details;
        bool locked = false;
    };
    void rememberClosed(BrowserPane *pane);
    void showTabMenu(QTabWidget *group, const QPoint &position);
    void syncTabActions();
    void saveSession();
    void navigateCurrentTo(const QString &path);
    void runSearch();
    void syncSearchBox();

    void createEditActions();
    void createProgressWidgets();
    void showContextMenu(BrowserPane *pane, const QPoint &globalPosition);
    void showSidebarMenu(const QString &path, const QPoint &globalPosition);
    /// Submenú «Ordenar por» de la carpeta de `pane`.
    void addSortMenu(QMenu *menu, BrowserPane *pane);
    void fillSortMenu(QMenu *sortMenu, BrowserPane *pane);
    void updateEditActions();
    void copyToClipboard(bool cut);
    void copyToClipboard(bool cut, const QStringList &paths);
    /// Papelera o borrado definitivo de `paths` (Supr y Mayús+Supr, en la
    /// lista y en el árbol). Las pestañas que estén dentro se van antes a la
    /// carpeta madre, para no quedarse mirando una carpeta que ya no existe.
    void removePaths(const QStringList &paths, bool permanently);
    /// Atajos y menú del árbol: copiar, cortar y borrar la carpeta elegida en él.
    void createSidebarActions();
    /// Copia o mueve `paths` a `destination` (pegar y soltar acaban aquí).
    void transfer(const QStringList &paths, const QString &destination, bool move);
    /// Opciones de pegar o soltar: preguntar en los choques y comprobar o no las copias.
    ops::TransferOptions transferOptions(bool move);
    bool movesByDefault(const QString &source, const QString &destination) const;
    bool askPermanentDelete(const QStringList &paths, const QString &reason);
    void onInterruptedOperationsFound(const QList<journal::Operation> &operations);
    RecoveryChoice askRecovery(const QList<journal::Operation> &operations);
    void onActionStarted(quint64 id, ActionKind kind);
    void onActionProgressed(quint64 id, const ops::Progress &progress);
    void onActionFinished(const ActionResult &result);
    void onRunningCountChanged(int count);
    void report(const QString &message, bool isError, const QStringList &details = {});

    tasks::Scheduler &m_scheduler;
    fs::DirectoryWatcher m_watcher;
    fs::VolumeMonitor m_volumeMonitor;
    fs::DeviceMap m_deviceMap;   ///< Dice al planificador en qué unidad está cada ruta.

    QTabWidget *m_tabs = nullptr;
    Sidebar *m_sidebar = nullptr;
    PathBar *m_pathBar = nullptr;
    QSplitter *m_splitter = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_unitsLabel = nullptr;

    FileActions *m_actions = nullptr;
    std::function<bool(const QStringList &)> m_deleteConfirmation;
    std::function<RecoveryChoice(const QList<journal::Operation> &)> m_recoveryChoice;
    QHash<quint64, ActionKind> m_runningKinds;
    QHash<quint64, int> m_requestedCounts;   ///< Cuántos elementos se pidieron en cada acción.
    QList<quint64> m_extractHereIds;          ///< Extracciones en la misma carpeta (sin carpeta nueva).
    /// Lo que se pidió en cada extracción en marcha: si resulta que el
    /// comprimido tiene contraseña, se pide y se repite tal cual.
    struct ExtractRequest
    {
        QString archivePath;
        QStringList innerPaths;
        QString innerFolder;
        bool intoNewFolder = false;
    };
    QHash<quint64, ExtractRequest> m_extractRequests;
    /// Varios comprimidos extraídos de una vez: se informa al terminar el último.
    struct ExtractBatch
    {
        QSet<quint64> pending;                 ///< Tareas que faltan por terminar.
        /// En la misma carpeta van de uno en uno, para que dos comprimidos con
        /// nombres iguales dentro no se crucen: aquí esperan los siguientes.
        QStringList queue;
        int archives = 0;
        int done = 0;                          ///< Terminados sin errores ni cancelación.
        int failed = 0;
        int cancelled = 0;
        int created = 0;                       ///< Elementos nuevos (o carpetas nuevas).
        int skipped = 0;
        bool here = false;                     ///< En la misma carpeta, sin carpeta nueva.
        QHash<QString, QStringList> createdNames;   ///< Carpeta -> nombres nuevos, para seleccionarlos.
    };
    QHash<quint64, std::shared_ptr<ExtractBatch>> m_extractBatches;
    quint64 m_renameAfterCreateId = 0;       ///< Acción "nuevo…" cuyo resultado se deja listo para nombrar.

    // Indicador de avance en la barra de estado.
    QWidget *m_progressBox = nullptr;
    QLabel *m_progressLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QToolButton *m_cancelButton = nullptr;
    QToolButton *m_detailsButton = nullptr;
    QDockWidget *m_transfersDock = nullptr;
    TransfersPanel *m_transfersPanel = nullptr;
    ops::CollisionAsker m_testCollisionAnswer;
    std::function<bool(class BulkRenameDialog &)> m_bulkRenameDriver;
    QAction *m_bulkRenameAction = nullptr;
    QAction *m_organizeAction = nullptr;
    QAction *m_duplicatesAction = nullptr;
    QAction *m_similarAction = nullptr;
    QAction *m_tagsAction = nullptr;
    QAction *m_syncAction = nullptr;
    QAction *m_preferencesAction = nullptr;
    QAction *m_printAction = nullptr;
    int m_listIconSize = 16;
    std::shared_ptr<tags::TagStore> m_tagStore;
    std::shared_ptr<journal::Journal> m_journal;
    /// Las etiquetas siguen a lo que movió, renombró o deshizo una operación.
    void followTags(const ActionResult &result);
    void refreshTagsInPanes();
    std::function<bool(class SimilarImagesDialog &)> m_similarDriver;
    /// La unidad de `folder` y las raíces de todas.
    QPair<QString, QStringList> volumesFor(const QString &folder);
    std::function<bool(class DuplicatesDialog &)> m_duplicatesDriver;
    std::function<void(class SyncDialog &)> m_syncDriver;
    std::function<void(class PreferencesDialog &)> m_preferencesDriver;
    std::function<void(const QString &, int)> m_printDriver;
    std::function<bool(class OrganizeDialog &)> m_organizeDriver;
    QTimer m_progressDelay;   ///< El indicador solo aparece si la acción no es instantánea.

    TrashDialog *m_trashDialog = nullptr;

    QAction *m_backAction = nullptr;
    QAction *m_forwardAction = nullptr;
    QAction *m_upAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_newTabAction = nullptr;
    QAction *m_closeTabAction = nullptr;
    QAction *m_duplicateTabAction = nullptr;
    QAction *m_showHiddenAction = nullptr;
    QAction *m_binaryUnitsAction = nullptr;
    QAction *m_folderSizesAction = nullptr;
    QAction *m_filterAction = nullptr;
    QAction *m_searchAction = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    index::IndexService *m_indexService = nullptr;
    index::ContentIndexService *m_contentIndexService = nullptr;
    QAction *m_contentIndexAction = nullptr;
    QAction *m_updateIndexAction = nullptr;
    std::shared_ptr<thumbs::ThumbnailCache> m_thumbnailCache;
    thumbs::ThumbnailService *m_thumbnailService = nullptr;
    QAction *m_detailsAction = nullptr;
    QAction *m_thumbnailsAction = nullptr;
    QAction *m_columnsAction = nullptr;
    QAction *m_dualPaneAction = nullptr;
    QAction *m_switchPaneAction = nullptr;
    QAction *m_copyToOtherAction = nullptr;
    QAction *m_moveToOtherAction = nullptr;
    QTabWidget *m_leftTabs = nullptr;
    QTabWidget *m_rightTabs = nullptr;   ///< Solo con doble panel.
    QWidget *m_leftMark = nullptr;
    QWidget *m_rightMark = nullptr;
    QWidget *m_rightBox = nullptr;
    QSplitter *m_centerSplitter = nullptr;
    QList<QAction *> m_paneActions;      ///< Atajos que solo actúan en la zona de archivos.
    QList<ClosedTab> m_closedTabs;       ///< Las cerradas, la más reciente primero.
    QAction *m_reopenTabAction = nullptr;
    QAction *m_pinTabAction = nullptr;
    QAction *m_lockTabAction = nullptr;
    QByteArray m_detailsHeader;          ///< Anchos de columnas guardados en la sesión.
    QHash<int, QAction *> m_thumbnailSizeActions;   ///< Por tamaño en píxeles.
    QAction *m_largerThumbnailsAction = nullptr;
    QAction *m_smallerThumbnailsAction = nullptr;
    int m_thumbnailSize = 160;
    void syncViewActions();
    /// Añade al menú "Agregar a Favoritos" / "Quitar de Favoritos" según
    /// `paths` (`thisFolder`: es la carpeta que se está viendo).
    void addFavoriteActions(QMenu *menu, const QStringList &paths, bool thisFolder = false);
    /// Comprime lo seleccionado en la carpeta actual.
    void compressSelection(BrowserPane *pane, archive::Format format);
    /// Nombre libre en `folder` para `stem` + `extension` ("x", "x (2)"…).
    static QString freeName(const QString &folder, const QString &stem, const QString &extension,
                            const QSet<QString> &taken = {});
    /// Pone en marcha una extracción y devuelve su id (0 si no se pudo).
    /// `reserved` guarda las carpetas nuevas ya elegidas en esta misma tanda,
    /// que aún no existen en el disco.
    quint64 startExtraction(const QString &archivePath, const QStringList &innerPaths, const QString &innerFolder,
                            bool intoNewFolder, QSet<QString> *reserved = nullptr);
    /// Si la extracción es de una tanda, la anota. Devuelve true si ya se
    /// informó (o no hay que informar aún); en `summary` deja el resumen de la
    /// tanda cuando terminó la última.
    bool noteBatchExtraction(const ActionResult &result, QString &summary);
    /// Pone en marcha el siguiente comprimido en espera de la tanda, si queda.
    void startNextInBatch(const std::shared_ptr<ExtractBatch> &batch);
    bool m_splitterRestored = false;   ///< Había una disposición guardada de los paneles.
    bool m_firstShowDone = false;
    PreviewPanel *m_previewPanel = nullptr;
    InlinePlayer *m_inlinePlayer = nullptr;
    QAction *m_inlinePlaybackAction = nullptr;
    QAction *m_previewAction = nullptr;
    void updatePreview();
    QLabel *m_indexLabel = nullptr;   ///< "Indexando…" en la barra de estado.
    QAction *m_indexAction = nullptr;
    void runIndexWizard();
    void saveIndexRoots();
    void updateIndexLabel();
    /// Menú Ver → Actualizar los índices ahora.
    void updateIndexesNow();
    void saveContentIndexRoots();
    QToolButton *m_searchOptionsButton = nullptr;
    QHash<int, QAction *> m_scopeActions;   ///< Por SearchScope.
    QAction *m_searchInNameAction = nullptr;
    QAction *m_searchInContentAction = nullptr;
    QAction *m_searchCaseAction = nullptr;
    SearchScope m_searchScope = SearchScope::Subfolders;
    QStringList m_chosenVolumes;
    QAction *m_searchDatesAction = nullptr;
    std::function<QList<fs::Volume>()> m_searchVolumeSource;
    QStringList m_recentSearches;
    void rememberSearch(const QString &text);
    void showRecentSearches();
    void buildSearchOptions();
    void updateSearchHints();
    bool chooseSearchVolumes();
    /// Cuadro «Fechas…»: pone en el buscador un filtro modified:/created: con
    /// el intervalo elegido (o lo quita) y busca.
    void chooseSearchDates();
    QList<fs::Volume> searchVolumes() const;
    QAction *m_editPathAction = nullptr;

    QAction *m_openAction = nullptr;
    QAction *m_newFolderAction = nullptr;
    QAction *m_newFileAction = nullptr;
    QAction *m_renameAction = nullptr;
    QAction *m_cutAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_pasteAction = nullptr;
    QAction *m_trashAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_selectAllAction = nullptr;
    QAction *m_showTrashAction = nullptr;
};

} // namespace eu::ui

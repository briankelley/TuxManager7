/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "processeswidget.h"
#include "os/processhelper.h"
#include "configuration.h"
#include "globals.h"
#include "logger.h"
#include "runtaskdialog.h"
#include "ui_processeswidget.h"
#include "ui/uihelper.h"
#include "win7/processactions.h"
#include "win7/selectcolumnsdialog.h"
#include "win7/win7views.h"
#include "win7/win7widgets.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStandardPaths>
#include <QStyle>
#include <QTreeView>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QMetaObject>

#include <algorithm>
#include <functional>
#include <signal.h>
#include <unistd.h>

ProcessesWidget::ProcessesWidget(OS::ProcessRefreshService *processRefreshService, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ProcessesWidget)
    , m_model(new OS::ProcessModel(this))
    , m_treeModel(new OS::ProcessTreeModel(this))
    , m_proxy(new OS::ProcessFilterProxy(this))
    , m_treeProxy(new QSortFilterProxyModel(this))
    , m_refreshTimer(new QTimer(this))
    , m_processRefreshService(processRefreshService)
{
    this->ui->setupUi(this);
    // before setupTable() configures and connects the header
    Win7::HeaderView::Install(this->ui->tableView);

    this->setupTable();
    this->setupWin7();

    connect(this->ui->searchEdit, &QLineEdit::textChanged, this, [this](const QString &text)
    {
        this->m_proxy->setFilterFixedString(text);
        this->m_treeProxy->setFilterFixedString(text);
        this->updateStatusBar();
    });
    connect(this->ui->runNewTaskButton, &QPushButton::clicked, this, &ProcessesWidget::runNewTask);
    connect(this->ui->openTerminalButton, &QPushButton::clicked, this, &ProcessesWidget::openTerminal);
    connect(this->m_refreshTimer, &QTimer::timeout, this, &ProcessesWidget::onTimerTick);
    connect(this->m_processRefreshService, &OS::ProcessRefreshService::snapshotReady, this, &ProcessesWidget::onRefreshFinished);

    // MainWindow controls active/inactive state based on current top tab.
}

ProcessesWidget::~ProcessesWidget()
{
    delete this->ui;
}

void ProcessesWidget::ClearSearchFilter()
{
    this->ui->searchEdit->clear();
}

bool ProcessesWidget::SelectProcessByPid(pid_t pid)
{
    return this->m_treeViewMode ? this->selectProcessInTree(pid) : this->selectProcessInTable(pid);
}

bool ProcessesWidget::selectProcessInTable(pid_t pid)
{
    if (pid <= 0)
        return false;

    for (int row = 0; row < this->m_model->rowCount(); ++row)
    {
        const QModelIndex sourceIdx = this->m_model->index(row, OS::ProcessModel::ColPid);
        if (!sourceIdx.isValid())
            continue;
        if (static_cast<pid_t>(this->m_model->data(sourceIdx, Qt::UserRole).toLongLong()) != pid)
            continue;

        const QModelIndex proxyIdx = this->m_proxy->mapFromSource(sourceIdx);
        if (!proxyIdx.isValid())
            return false;

        QItemSelectionModel *selectionModel = this->ui->tableView->selectionModel();
        if (!selectionModel)
            return false;

        selectionModel->clearSelection();
        selectionModel->select(proxyIdx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selectionModel->setCurrentIndex(proxyIdx, QItemSelectionModel::NoUpdate);
        this->ui->tableView->scrollTo(proxyIdx, QAbstractItemView::PositionAtCenter);
        return true;
    }

    return false;
}

bool ProcessesWidget::selectProcessInTree(pid_t pid)
{
    if (pid <= 0)
        return false;

    const QModelIndex sourceIdx = this->m_treeModel->IndexForPid(pid);
    if (!sourceIdx.isValid())
        return false;

    const QModelIndex proxyIdx = this->m_treeProxy->mapFromSource(sourceIdx);
    if (!proxyIdx.isValid())
        return false;

    QItemSelectionModel *selectionModel = this->m_treeView->selectionModel();
    if (!selectionModel)
        return false;

    selectionModel->clearSelection();
    selectionModel->select(proxyIdx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    selectionModel->setCurrentIndex(proxyIdx, QItemSelectionModel::NoUpdate);
    this->m_treeView->scrollTo(proxyIdx, QAbstractItemView::PositionAtCenter);
    this->m_treeView->expand(proxyIdx.parent());
    return true;
}

// ── Private setup ─────────────────────────────────────────────────────────────

void ProcessesWidget::setupTable()
{
    // 3: Windows 7 default columns (TuxManager7)
    // 4: Windows 7 column widths, fitted to the list
    static constexpr int PROCESS_COLUMN_SCHEMA_VERSION = 4;
    const int savedProcessColumnSchemaVersion = CFG->ProcessColumnSchemaVersion;
    const bool resetProcessHeaderState = savedProcessColumnSchemaVersion < 1;
    const bool migrateProcessNameFirstLayout = savedProcessColumnSchemaVersion < 2;
    if (resetProcessHeaderState && CFG->ProcessListSortColumn > OS::ProcessModel::ColMemVirt)
        CFG->ProcessListSortColumn += 3;

    this->m_proxy->setSourceModel(this->m_model);
    this->m_treeProxy->setSourceModel(this->m_treeModel);
    this->m_treeProxy->setSortRole(Qt::UserRole);
    this->m_treeProxy->setFilterRole(Qt::DisplayRole);
    this->m_treeProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    this->m_treeProxy->setFilterKeyColumn(-1);
    this->m_treeProxy->setRecursiveFilteringEnabled(true);

    // Load persisted view toggles
    this->m_proxy->ShowKernelTasks     = CFG->ShowKernelTasks;
    this->m_proxy->ShowOtherUsersProcs = CFG->ShowOtherUsersProcs;
    this->m_model->SetShowKernelTasks(CFG->ShowKernelTasks);
    this->m_model->SetShowOtherUsersProcs(CFG->ShowOtherUsersProcs);

    QTableView *tv = this->ui->tableView;
    this->m_treeView = new QTreeView(this);
    tv->setIconSize(QSize(16, 16));
    this->m_treeView->setIconSize(QSize(16, 16));
    this->applyIconSetting();

    if (QVBoxLayout *vl = qobject_cast<QVBoxLayout *>(this->layout()))
    {
        const int tablePos = vl->indexOf(tv);
        if (tablePos >= 0)
            vl->insertWidget(tablePos + 1, this->m_treeView);
    }

    tv->setModel(this->m_proxy);
    auto *copyPids = new QAction(this);
    copyPids->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    copyPids->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    this->addAction(copyPids);
    connect(copyPids, &QAction::triggered, this, &ProcessesWidget::copySelectedPidsToClipboard);
    tv->sortByColumn(CFG->ProcessListSortColumn, static_cast<Qt::SortOrder>(CFG->ProcessListSortOrder));

    QHeaderView *hv = tv->horizontalHeader();
    hv->setSectionsMovable(true);
    hv->setStretchLastSection(false);
    hv->setContextMenuPolicy(Qt::CustomContextMenu);
    hv->setSectionResizeMode(QHeaderView::Interactive);
    hv->setMinimumSectionSize(30);
    connect(hv, &QHeaderView::customContextMenuRequested, this, [this, hv](const QPoint &pos)
    {
        this->showHeaderContextMenu(hv, OS::ProcessModel::ColCount, [this](int col)
        {
            return this->m_model->headerData(col, Qt::Horizontal).toString();
        }, pos);
    });
    connect(hv, &QHeaderView::sectionMoved, this, [this]() { this->saveTableHeaderState(); });
    connect(hv, &QHeaderView::sectionResized, this, [this]() { this->saveTableHeaderState(); });

    connect(hv, &QHeaderView::sortIndicatorChanged, this, [this](int column, Qt::SortOrder order)
    {
        if (!this->m_persistSettings)
            return;
        CFG->ProcessListSortColumn = column;
        CFG->ProcessListSortOrder  = static_cast<int>(order);
    });

    tv->verticalHeader()->hide();
    tv->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tv->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tv->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(tv, &QTableView::customContextMenuRequested, this, &ProcessesWidget::onTableContextMenu);
    Win7::OpenKeyboardMenusAtSelection(tv);

    // Reasonable default column widths
    tv->setColumnWidth(OS::ProcessModel::ColPid,      60);
    tv->setColumnWidth(OS::ProcessModel::ColName,    160);
    tv->setColumnWidth(OS::ProcessModel::ColUser,     90);
    tv->setColumnWidth(OS::ProcessModel::ColState,    90);
    tv->setColumnWidth(OS::ProcessModel::ColCpu,      65);
    tv->setColumnWidth(OS::ProcessModel::ColMemRss,   80);
    tv->setColumnWidth(OS::ProcessModel::ColMemVirt,  80);
    tv->setColumnWidth(OS::ProcessModel::ColMemShared, 80);
    tv->setColumnWidth(OS::ProcessModel::ColMemText,  80);
    tv->setColumnWidth(OS::ProcessModel::ColMemData,  80);
    tv->setColumnWidth(OS::ProcessModel::ColIoReads,  90);
    tv->setColumnWidth(OS::ProcessModel::ColIoWrites, 90);
    tv->setColumnWidth(OS::ProcessModel::ColIoReadsPerSec, 100);
    tv->setColumnWidth(OS::ProcessModel::ColIoWritesPerSec, 100);
    tv->setColumnWidth(OS::ProcessModel::ColThreads,  65);
    tv->setColumnWidth(OS::ProcessModel::ColPriority, 65);
    tv->setColumnWidth(OS::ProcessModel::ColNice,     50);
    // Hide less-common columns by default
    hv->hideSection(OS::ProcessModel::ColMemVirt);
    hv->hideSection(OS::ProcessModel::ColMemShared);
    hv->hideSection(OS::ProcessModel::ColMemText);
    hv->hideSection(OS::ProcessModel::ColMemData);
    hv->hideSection(OS::ProcessModel::ColPriority);
    hv->hideSection(OS::ProcessModel::ColNice);
    hv->hideSection(OS::ProcessModel::ColIoReads);
    hv->hideSection(OS::ProcessModel::ColIoWrites);
    hv->hideSection(OS::ProcessModel::ColIoReadsPerSec);
    hv->hideSection(OS::ProcessModel::ColIoWritesPerSec);
    if (!resetProcessHeaderState && !CFG->ProcessListHeaderState.isEmpty())
    {
        hv->restoreState(CFG->ProcessListHeaderState);
    }
    if (migrateProcessNameFirstLayout)
    {
        // Through 1.0.8, PID was the first column. Migrate it once so names and icons
        // lead both process views, then preserve any column order chosen by the user.
        hv->moveSection(hv->visualIndex(OS::ProcessModel::ColName), 0);
    }
    // Also when nothing was saved yet (the tab was never shown)
    if (savedProcessColumnSchemaVersion < 4 || CFG->ProcessListHeaderState.isEmpty())
    {
        // Windows 7 shows Image Name, User Name, CPU, Memory (Private Working Set)
        // and Description, sorted by Image Name; measured widths 91, 64, 33, 70
        // and 74 px fill the list less a scroll bar
        for (int c = 0; c < OS::ProcessModel::ColCount; ++c)
            hv->setSectionHidden(c, true);
        const QVector<Win7::ColumnWidth> columns = {
            { OS::ProcessModel::ColName, 91 }, { OS::ProcessModel::ColUser, 64 }, { OS::ProcessModel::ColCpu, 33 },
            { OS::ProcessModel::ColMemPrivate, 70 }, { OS::ProcessModel::ColDescription, 74 } };
        for (int i = 0; i < columns.size(); ++i)
        {
            hv->setSectionHidden(columns.at(i).Section, false);
            hv->moveSection(hv->visualIndex(columns.at(i).Section), i);
            tv->setColumnWidth(columns.at(i).Section, Win7::Scaled(this, columns.at(i).Win7Width));
        }
        tv->setColumnWidth(OS::ProcessModel::ColPid, Win7::Scaled(this, 50));
        tv->setColumnWidth(OS::ProcessModel::ColCmdline, Win7::Scaled(this, 300));
        tv->sortByColumn(OS::ProcessModel::ColName, Qt::AscendingOrder);
        Win7::FitColumnsWhenShown(tv, hv, columns);
    }
    this->m_tableHeaderPersistenceEnabled = true;

    this->m_treeView->setModel(this->m_treeProxy);
    this->m_treeView->setSortingEnabled(true);
    this->m_treeView->sortByColumn(CFG->ProcessListSortColumn, static_cast<Qt::SortOrder>(CFG->ProcessListSortOrder));
    this->m_treeView->setAlternatingRowColors(true);
    this->m_treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    this->m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    this->m_treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    this->m_treeView->setRootIsDecorated(true);
    // In the past we had PID for the original tree column, it looked odd since icons were added so now we show the hierarchy beside names and icons instead.
    this->m_treeView->setTreePosition(OS::ProcessTreeModel::ColName);
    this->m_treeView->setItemsExpandable(true);
    this->m_treeView->setAnimated(false);
    this->m_treeView->setUniformRowHeights(true);
    QHeaderView *treeHeader = this->m_treeView->header();
    treeHeader->setSectionsMovable(true);
    treeHeader->setContextMenuPolicy(Qt::CustomContextMenu);
    treeHeader->setSectionResizeMode(QHeaderView::Interactive);
    treeHeader->setStretchLastSection(false);
    connect(treeHeader, &QHeaderView::customContextMenuRequested, this, [this, treeHeader](const QPoint &pos)
    {
        this->showHeaderContextMenu(treeHeader, OS::ProcessTreeModel::ColCount, [this](int col)
        {
            return this->m_treeModel->headerData(col, Qt::Horizontal).toString();
        }, pos);
    });
    connect(treeHeader, &QHeaderView::sectionMoved, this, [this]() { this->saveTreeHeaderState(); });
    connect(treeHeader, &QHeaderView::sectionResized, this, [this]() { this->saveTreeHeaderState(); });
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColName, 220);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColUser, 90);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColState, 90);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColCpu, 65);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColMemRss, 80);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColMemVirt, 80);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColMemShared, 80);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColMemText, 80);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColMemData, 80);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColIoReads, 90);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColIoWrites, 90);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColIoReadsPerSec, 100);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColIoWritesPerSec, 100);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColThreads, 65);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColPriority, 65);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColNice, 50);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColMemVirt, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColMemShared, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColMemText, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColMemData, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColPriority, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColNice, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColIoReads, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColIoWrites, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColIoReadsPerSec, true);
    this->m_treeView->setColumnHidden(OS::ProcessTreeModel::ColIoWritesPerSec, true);
    connect(this->m_treeView, &QTreeView::expanded, this, [this]() { this->m_treeView->resizeColumnToContents(OS::ProcessTreeModel::ColName); });
    connect(this->m_treeView, &QTreeView::collapsed, this, [this]() { this->m_treeView->resizeColumnToContents(OS::ProcessTreeModel::ColName); });
    if (!resetProcessHeaderState && !CFG->ProcessTreeHeaderState.isEmpty())
    {
        treeHeader->restoreState(CFG->ProcessTreeHeaderState);
    }
    if (migrateProcessNameFirstLayout)
        treeHeader->moveSection(treeHeader->visualIndex(OS::ProcessTreeModel::ColName), 0);
    this->m_treeView->setColumnWidth(OS::ProcessTreeModel::ColPid, 65);
    // Not syncAllProcessColumnVisibility(): it shows every column visible in
    // either view, and the unused tree keeps the upstream columns
    this->copyTableColumnsToTree();
    this->m_treeHeaderPersistenceEnabled = true;
    if (savedProcessColumnSchemaVersion < PROCESS_COLUMN_SCHEMA_VERSION)
    {
        CFG->ProcessColumnSchemaVersion = PROCESS_COLUMN_SCHEMA_VERSION;
        this->saveTableHeaderState();
        this->saveTreeHeaderState();
    }
    connect(this->m_treeView, &QTreeView::customContextMenuRequested, this, &ProcessesWidget::onTreeContextMenu);
    Win7::OpenKeyboardMenusAtSelection(this->m_treeView);

    // Del keyboard shortcut: End Process (with the Windows 7 confirmation)
    QAction *terminate_action = new QAction(tr("&End Process"), this);
    terminate_action->setShortcut(QKeySequence::Delete);
    terminate_action->setShortcutContext(Qt::WidgetShortcut);
    connect(terminate_action, &QAction::triggered, this, &ProcessesWidget::endSelectedProcess);
    tv->addAction(terminate_action);
    this->m_treeView->addAction(terminate_action);

    this->updateIOMetricsEnabledState(false);

    this->setTreeViewMode(CFG->ProcessTreeView);
}

void ProcessesWidget::setTreeViewMode(bool enabled)
{
    this->m_treeViewMode = enabled;
    CFG->ProcessTreeView = enabled;

    if (enabled)
    {
        this->m_treeModel->SetProcesses(this->m_lastProcessSnapshot.isEmpty() ? this->m_model->GetProcesses() : this->m_lastProcessSnapshot);
        if (this->m_treeModel->rowCount() > 0)
            this->m_treeView->resizeColumnToContents(OS::ProcessTreeModel::ColName);
    }

    if (!this->m_treeView || !this->ui->tableView)
        return;

    this->ui->tableView->setVisible(!enabled);
    this->m_treeView->setVisible(enabled);
    this->updateStatusBar();
}

void ProcessesWidget::SetActive(bool active)
{
    if (this->m_active == active)
        return;

    this->m_active = active;
    if (active)
    {
        // Refresh immediately when user switches to Processes tab.
        this->startRefresh();
        this->m_refreshTimer->start(CFG->RefreshRateMs);
    } else
    {
        this->m_refreshTimer->stop();
        this->m_refreshPending = false;
    }
}

// ── Slots ─────────────────────────────────────────────────────────────────────

void ProcessesWidget::onTimerTick()
{
    if (CFG->RefreshPaused)
        return;
    this->startRefresh();
}

void ProcessesWidget::startRefresh()
{
    if (CFG->RefreshPaused)
    {
        this->m_refreshPending = false;
        return;
    }

    if (this->m_tableContextMenuOpen)
    {
        this->m_refreshPending = true;
        return;
    }

    if (this->m_refreshInFlight)
    {
        this->m_refreshPending = true;
        return;
    }

    this->m_refreshInFlight = true;
    this->m_refreshPending = false;
    ++this->m_refreshToken;

    OS::Process::LoadOptions options;
    options.IncludeKernelTasks = this->m_proxy->ShowKernelTasks;
    options.IncludeOtherUsers = this->m_proxy->ShowOtherUsersProcs;
    options.MyUID = ::getuid();
    options.CollectIOMetrics = CFG->IOMetricsEnabled;
    options.IsSuperuser = CFG->IsSuperuser;
    options.EffectiveUID = CFG->EUID;

    this->m_processRefreshService->RequestSnapshot(OS::ProcessRefreshService::Consumer::Processes,
                                                   this->m_refreshToken,
                                                   options);
}

void ProcessesWidget::onRefreshFinished(int consumer, quint64 token, const QList<OS::Process> &processes, int totalTasks, qlonglong totalThreads)
{
    if (consumer != static_cast<int>(OS::ProcessRefreshService::Consumer::Processes) || token != this->m_refreshToken)
        return;

    this->m_refreshInFlight = false;

    if (!this->m_active)
        return;

    if (this->m_tableContextMenuOpen)
    {
        this->m_refreshPending = true;
        return;
    }

    UIHelper::TableSelectionSnapshot tableSnapshot;
    QList<pid_t> treeSelection;
    QSet<pid_t> expandedPids;
    pid_t treeCurrentPid = 0;
    int treeScroll = 0;

    if (!this->m_treeViewMode)
    {
        tableSnapshot = UIHelper::CaptureTableSelection(this->ui->tableView, OS::ProcessModel::ColPid, std::bind(&ProcessesWidget::tableSelectionKeyFromProxy, this, std::placeholders::_1));
    } else
    {
        treeSelection = this->selectedPids();
        this->captureExpandedTreePids(QModelIndex(), expandedPids);

        if (QItemSelectionModel *sel = this->m_treeView->selectionModel())
        {
            const QModelIndex cur = sel->currentIndex();
            if (cur.isValid())
            {
                const QModelIndex src = this->m_treeProxy->mapToSource(cur.sibling(cur.row(), OS::ProcessTreeModel::ColPid));
                if (src.isValid())
                    treeCurrentPid = static_cast<pid_t>(this->m_treeModel->data(src, Qt::UserRole).toLongLong());
            }
        }
        if (QScrollBar *sb = this->m_treeView->verticalScrollBar())
            treeScroll = sb->value();
    }
    this->m_lastProcessSnapshot = processes;
    this->m_totalTasks = totalTasks;
    this->m_totalThreads = totalThreads;
    if (this->m_appRegistry)
        this->m_appRegistry->Annotate(this->m_lastProcessSnapshot);
    this->m_model->SetProcesses(this->m_lastProcessSnapshot);

    if (this->m_treeViewMode)
    {
        this->m_treeModel->SetProcesses(this->m_lastProcessSnapshot);
        this->restoreTreeStateDeferred(expandedPids, treeSelection, treeCurrentPid, treeScroll);
    } else
    {
        UIHelper::RestoreTableSelection(
            this->ui->tableView,
            OS::ProcessModel::ColPid,
            this->m_model->rowCount(),
            [this](int row) -> QModelIndex { return this->m_model->index(row, OS::ProcessModel::ColPid); },
            [this](const QModelIndex &sourceIndex) -> QModelIndex { return this->m_proxy->mapFromSource(sourceIndex); },
            [this](const QModelIndex &sourceKeyIndex) -> QVariant { return this->m_model->data(sourceKeyIndex, Qt::UserRole); },
            tableSnapshot);
    }

    // Update once after both models are ready, including thread-only changes.
    this->updateStatusBar();
    if (this->m_pendingSelectPid > 0 && this->SelectProcessByPid(this->m_pendingSelectPid))
        this->m_pendingSelectPid = 0;

    if (this->m_active && this->m_refreshPending && !CFG->RefreshPaused)
    {
        this->m_refreshPending = false;
        QMetaObject::invokeMethod(this, &ProcessesWidget::startRefresh, Qt::QueuedConnection);
    }
}

void ProcessesWidget::GoToProcess(pid_t pid)
{
    this->ui->tableView->setFocus();
    if (this->SelectProcessByPid(pid))
        return;
    // It may belong to another user: show everyone's processes, then select it
    this->m_pendingSelectPid = pid;
    if (!this->m_proxy->ShowOtherUsersProcs)
    {
        this->setShowOtherUsersProcesses(true);
        this->updateAllUsersControls();
    }
    this->RefreshNow();
}

void ProcessesWidget::onHeaderContextMenu(const QPoint &pos)
{
    QHeaderView *hv = this->ui->tableView->horizontalHeader();
    this->showHeaderContextMenu(hv, OS::ProcessModel::ColCount, [this](int col)
    {
        return this->m_model->headerData(col, Qt::Horizontal).toString();
    }, pos);
}

void ProcessesWidget::showHeaderContextMenu(QHeaderView *header, int columnCount, const std::function<QString(int)> &titleForColumn, const QPoint &pos)
{
    if (!header)
        return;

    QMenu menu(this);

    for (int col = 0; col < columnCount; ++col)
    {
        QAction *action = menu.addAction(titleForColumn(col));
        action->setCheckable(true);
        action->setChecked(!header->isSectionHidden(col));
        action->setData(col);
    }

    UIHelper::AddGlobalContextMenuItems(&menu, this);

    const QAction *chosen = menu.exec(header->mapToGlobal(pos));
    if (!chosen)
        return;

    const int col = chosen->data().toInt();
    this->syncProcessColumnVisibility(col, !chosen->isChecked());
    this->saveTableHeaderState();
    this->saveTreeHeaderState();
    this->updateIOMetricsEnabledState();
}

void ProcessesWidget::saveTableHeaderState() const
{
    if (!this->m_tableHeaderPersistenceEnabled)
        return;

    if (QHeaderView *header = this->ui->tableView ? this->ui->tableView->horizontalHeader() : nullptr)
        CFG->ProcessListHeaderState = header->saveState();
}

void ProcessesWidget::saveTreeHeaderState() const
{
    if (!this->m_treeHeaderPersistenceEnabled)
        return;

    if (this->m_treeView && this->m_treeView->header())
        CFG->ProcessTreeHeaderState = this->m_treeView->header()->saveState();
}

void ProcessesWidget::syncProcessColumnVisibility(int column, bool hidden)
{
    if (column < 0 || column >= OS::ProcessModel::ColCount)
        return;

    if (QHeaderView *tableHeader = this->ui && this->ui->tableView ? this->ui->tableView->horizontalHeader() : nullptr)
        tableHeader->setSectionHidden(column, hidden);
    if (this->m_treeView)
        this->m_treeView->setColumnHidden(column, hidden);
}

void ProcessesWidget::syncAllProcessColumnVisibility()
{
    if (!this->ui || !this->ui->tableView || !this->m_treeView)
        return;

    QHeaderView *tableHeader = this->ui->tableView->horizontalHeader();
    QHeaderView *treeHeader = this->m_treeView->header();
    if (!tableHeader || !treeHeader)
        return;

    for (int col = 0; col < OS::ProcessModel::ColCount; ++col)
    {
        const bool visible = !tableHeader->isSectionHidden(col) || !treeHeader->isSectionHidden(col);
        this->syncProcessColumnVisibility(col, !visible);
    }
}

bool ProcessesWidget::anyIOMetricsColumnVisible() const
{
    const QHeaderView *tableHeader = this->ui && this->ui->tableView ? this->ui->tableView->horizontalHeader() : nullptr;
    if (!tableHeader)
        return false;

    return !tableHeader->isSectionHidden(OS::ProcessModel::ColIoReads)
           || !tableHeader->isSectionHidden(OS::ProcessModel::ColIoWrites)
           || !tableHeader->isSectionHidden(OS::ProcessModel::ColIoReadsPerSec)
           || !tableHeader->isSectionHidden(OS::ProcessModel::ColIoWritesPerSec);
}

void ProcessesWidget::updateIOMetricsEnabledState(bool triggerImmediateRefresh)
{
    const bool enabled = this->anyIOMetricsColumnVisible();
    const bool changed = (CFG->IOMetricsEnabled != enabled);

    CFG->IOMetricsEnabled = enabled;

    if (changed && enabled && triggerImmediateRefresh && this->m_active && !CFG->RefreshPaused && !this->m_tableContextMenuOpen)
        this->startRefresh();
}

void ProcessesWidget::onTableContextMenu(const QPoint &pos)
{
    this->showWin7ContextMenu(this->ui->tableView, pos);
}

void ProcessesWidget::onTreeContextMenu(const QPoint &pos)
{
    this->showWin7ContextMenu(this->m_treeView, pos);
}

void ProcessesWidget::showWin7ContextMenu(QAbstractItemView *view, const QPoint &pos)
{
    // Pause refresh during context menu so we don't loose the selection
    this->m_tableContextMenuOpen = true;

    const QModelIndex clicked = view->indexAt(pos);
    if (clicked.isValid() && view->selectionModel() && !view->selectionModel()->isRowSelected(clicked.row(), clicked.parent()))
        view->selectionModel()->select(clicked, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);

    if (!this->selectedProcesses().isEmpty())
    {
        QMenu menu(this);
        this->FillProcessMenu(&menu);
        menu.exec(view->viewport()->mapToGlobal(pos));
    }

    this->m_contextMenuTargetIndex = QModelIndex();
    this->m_tableContextMenuOpen = false;
    if (this->m_active && this->m_refreshPending && !CFG->RefreshPaused)
        this->startRefresh();
}

void ProcessesWidget::FillProcessMenu(QMenu *menu)
{
    const QList<OS::Process> selected = this->selectedProcesses();
    const bool any = !selected.isEmpty();
    const OS::Process proc = any ? selected.first() : OS::Process();
    const pid_t pid = proc.PID;
    const QString name = proc.Name;
    const quint64 started = proc.StartTimeTicks;

    // Windows 7 order: Open File Location, End Process, End Process Tree,
    // Set Priority, Set Affinity..., Properties, Go to Service(s)
    menu->addAction(tr("&Open File Location"), this, [pid]() { Win7::ProcessActions::OpenFileLocation(pid); })->setEnabled(any);
    menu->addAction(tr("Copy process IDs") + QLatin1Char('\t')
                    + QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C).toString(QKeySequence::NativeText),
                    this, &ProcessesWidget::copySelectedPidsToClipboard)->setEnabled(any);
    menu->addSeparator();
    menu->addAction(tr("&End Process"), this, [this, pid, name, started]()
    {
        if (Win7::ProcessActions::EndProcess(this, pid, name, started))
            QTimer::singleShot(500, this, &ProcessesWidget::RefreshNow);
    })->setEnabled(any);
    menu->addAction(tr("End Process &Tree"), this, [this, pid, name, started]()
    {
        if (Win7::ProcessActions::EndProcessTree(this, pid, name, started))
            QTimer::singleShot(500, this, &ProcessesWidget::RefreshNow);
    })->setEnabled(any);
    menu->addAction(tr("&Debug"), this, [this, pid, started]()
    {
        Win7::ProcessActions::Debug(this, pid, started);
    })->setEnabled(any);
    menu->addAction(tr("Create Dump &File"), this, [this, pid, started]()
    {
        Win7::ProcessActions::CreateDump(this, pid, started);
    })->setEnabled(any);
    menu->addSeparator();

    {
        QMenu *priorityMenu = menu->addMenu(tr("Set &Priority"));
        priorityMenu->setEnabled(any);
        auto *group = new QActionGroup(priorityMenu);
        const OS::Process::Win7Priority current = OS::Process::Win7PriorityOf(proc.Priority, proc.Nice);
        const struct { const char *label; OS::Process::Win7Priority value; } priorities[] =
        {
            { QT_TR_NOOP("&Realtime"),    OS::Process::Win7Realtime },
            { QT_TR_NOOP("&High"),        OS::Process::Win7High },
            { QT_TR_NOOP("&AboveNormal"), OS::Process::Win7AboveNormal },
            { QT_TR_NOOP("&Normal"),      OS::Process::Win7Normal },
            { QT_TR_NOOP("&BelowNormal"), OS::Process::Win7BelowNormal },
            { QT_TR_NOOP("&Low"),         OS::Process::Win7Low },
        };
        for (const auto &p : priorities)
        {
            QAction *a = priorityMenu->addAction(tr(p.label));
            a->setCheckable(true);
            a->setChecked(p.value == current);
            group->addAction(a);
            const OS::Process::Win7Priority value = p.value;
            connect(a, &QAction::triggered, this, [this, pid, value, started]()
            {
                Win7::ProcessActions::SetPriority(this, pid, value, started);
                QTimer::singleShot(300, this, &ProcessesWidget::RefreshNow);
            });
        }
    }
    menu->addAction(tr("Set &Affinity..."), this, [this, pid, name, started]() { Win7::ProcessActions::SetAffinity(this, pid, name, started); })->setEnabled(any);
    menu->addSeparator();
    menu->addAction(tr("P&roperties"), this, [pid]() { Win7::ProcessActions::Properties(pid); })->setEnabled(any);
    const QString service = any ? Win7::ProcessActions::ServiceOf(pid) : QString();
    QAction *goToService = menu->addAction(tr("&Go to Service(s)"), this, [this, service]() { emit this->goToServiceRequested(service); });
    goToService->setEnabled(!service.isEmpty());
}

// ── Helpers ───────────────────────────────────────────────────────────────────

void ProcessesWidget::updateStatusBar()
{
    int visible_tasks = 0;
    qlonglong visible_threads = 0;
    const QSortFilterProxyModel *proxy = this->m_treeViewMode ? this->m_treeProxy : this->m_proxy;
    const int thread_column = this->m_treeViewMode ? int(OS::ProcessTreeModel::ColThreads) : int(OS::ProcessModel::ColThreads);
    // Walk accepted rows, including children in collapsed branches and ancestors
    // retained by recursive tree filtering. Count once after each refresh/filter change.
    const auto count_rows = [&](const auto &self, const QModelIndex &parent) -> void
    {
        const int rows = proxy->rowCount(parent);
        visible_tasks += rows;
        for (int row = 0; row < rows; ++row)
        {
            visible_threads += qMax(0, proxy->index(row, thread_column, parent).data(Qt::UserRole).toInt());
            if (this->m_treeViewMode)
                self(self, proxy->index(row, 0, parent));
        }
    };
    count_rows(count_rows, QModelIndex());

    QString text = tr("Tasks: %1  Threads: %2").arg(visible_tasks).arg(visible_threads);
    if (visible_tasks < this->m_totalTasks)
        text += tr(" (Total including filtered items: Tasks: %1  Threads: %2)").arg(this->m_totalTasks).arg(this->m_totalThreads);

    this->ui->statusLabel->setText(text);
}

void ProcessesWidget::copyRowSelectionToClipboard()
{
    if (!this->ui->tableView || !this->ui->tableView->model())
        return;

    QModelIndexList selectedRowsIdx = this->ui->tableView->selectionModel()
                                      ? this->ui->tableView->selectionModel()->selectedRows()
                                      : QModelIndexList();
    QList<int> selectedRows;
    selectedRows.reserve(selectedRowsIdx.size());
    for (const QModelIndex &idx : selectedRowsIdx)
        selectedRows.append(idx.row());
    std::sort(selectedRows.begin(), selectedRows.end());

    const QModelIndex targetIndex = this->m_contextMenuTargetIndex.isValid()
                                    ? this->m_contextMenuTargetIndex
                                    : this->ui->tableView->currentIndex();

    if (selectedRows.size() > 1)
    {
        QGuiApplication::clipboard()->setText(UIHelper::GetVisibleRowsText(this->ui->tableView, selectedRows));
        return;
    }

    const int row = targetIndex.isValid() ? targetIndex.row() : selectedRows.value(0, -1);
    QGuiApplication::clipboard()->setText(UIHelper::GetVisibleRowText(this->ui->tableView, row));
}

QVariant ProcessesWidget::tableSelectionKeyFromProxy(const QModelIndex &proxyKeyIndex) const
{
    const QModelIndex srcIdx = this->m_proxy->mapToSource(proxyKeyIndex);
    if (!srcIdx.isValid())
        return {};
    return this->m_model->data(srcIdx, Qt::UserRole);
}

void ProcessesWidget::copyCellSelectionToClipboard()
{
    if (!this->ui->tableView || !this->ui->tableView->model())
        return;

    const QModelIndex targetIndex = this->m_contextMenuTargetIndex.isValid()
                                    ? this->m_contextMenuTargetIndex
                                    : this->ui->tableView->currentIndex();
    if (!targetIndex.isValid())
        return;

    QGuiApplication::clipboard()->setText(this->ui->tableView->model()->data(targetIndex, Qt::DisplayRole).toString());
}

void ProcessesWidget::copySelectedPidsToClipboard()
{
    const QList<pid_t> pids = this->selectedPids();
    if (pids.isEmpty())
        return;

    QStringList pidStrings;
    pidStrings.reserve(pids.size());
    for (pid_t pid : pids)
        pidStrings << QString::number(pid);

    QGuiApplication::clipboard()->setText(pidStrings.join(' '));
}

void ProcessesWidget::terminateSelectedProcesses()
{
    this->sendSignalToSelected(SIGTERM);
}

void ProcessesWidget::killSelectedProcesses()
{
    this->sendSignalToSelected(SIGKILL);
}

void ProcessesWidget::promptAndSendCustomSignal()
{
    bool ok = false;
    const int sig = QInputDialog::getInt(
        this,
        tr("Send custom signal"),
        tr("Signal number:"),
        1, 1, 64, 1, &ok);
    if (ok)
        this->sendSignalToSelected(sig);
}

void ProcessesWidget::runNewTask()
{
    RunTaskDialog(this).exec();
}

void ProcessesWidget::openTerminal()
{
    const QString terminal = findTerminalExecutable();
    if (terminal.isEmpty())
    {
        QMessageBox::warning(this, tr("Open terminal failed"), tr("No supported terminal emulator was found on this system."));
        return;
    }

    if (!QProcess::startDetached(terminal, {}))
    {
        QMessageBox::warning(this, tr("Open terminal failed"), tr("Failed to start terminal: %1").arg(terminal));
        return;
    }

    LOG_INFO(QString("Opened terminal via detached process: %1").arg(terminal));
}

void ProcessesWidget::setShowKernelTasks(bool checked)
{
    this->m_proxy->ShowKernelTasks = checked;
    this->m_model->SetShowKernelTasks(checked);
    CFG->ShowKernelTasks = checked;
    this->m_proxy->ApplyFilters();
    this->updateStatusBar();
    this->onTimerTick();
    LOG_DEBUG(QString("ShowKernelTasks = %1").arg(checked));
}

void ProcessesWidget::setShowOtherUsersProcesses(bool checked)
{
    this->m_proxy->ShowOtherUsersProcs = checked;
    this->m_model->SetShowOtherUsersProcs(checked);
    CFG->ShowOtherUsersProcs = checked;
    this->m_proxy->ApplyFilters();
    this->updateStatusBar();
    this->onTimerTick();
    LOG_DEBUG(QString("ShowOtherUsersProcs = %1").arg(checked));
}

void ProcessesWidget::setShowIcons(bool checked)
{
    CFG->ShowProcessIcons = checked;
    this->applyIconSetting();
    this->onTimerTick();
    LOG_DEBUG(QString("ShowProcessIcons = %1").arg(checked));
}

// Creates or drops the registry according to the setting and points both models at it.
void ProcessesWidget::applyIconSetting()
{
    // The registry also fills the Description column, so it stays even when icons are off
    if (!this->m_appRegistry)
        this->m_appRegistry = new OS::AppRegistry(this);
    this->m_model->SetAppRegistry(this->m_appRegistry);
    this->m_treeModel->SetAppRegistry(this->m_appRegistry);
    this->m_model->SetShowIcons(CFG->ShowProcessIcons);
    this->m_treeModel->SetShowIcons(CFG->ShowProcessIcons);
    // Rows whose data did not change emit no dataChanged, so repaint to add or drop their icons.
    this->ui->tableView->viewport()->update();
    this->m_treeView->viewport()->update();
}

void ProcessesWidget::captureExpandedTreePids(const QModelIndex &parentProxy, QSet<pid_t> &expandedPids) const
{
    const int rows = this->m_treeProxy->rowCount(parentProxy);
    for (int r = 0; r < rows; ++r)
    {
        const QModelIndex proxyIdx = this->m_treeProxy->index(r, OS::ProcessTreeModel::ColPid, parentProxy);
        if (!proxyIdx.isValid() || !this->m_treeView->isExpanded(proxyIdx))
            continue;

        const QModelIndex srcIdx = this->m_treeProxy->mapToSource(proxyIdx);
        if (srcIdx.isValid())
            expandedPids.insert(static_cast<pid_t>(this->m_treeModel->data(srcIdx, Qt::UserRole).toLongLong()));

        this->captureExpandedTreePids(proxyIdx, expandedPids);
    }
}

void ProcessesWidget::restoreExpandedTreePids(const QModelIndex &sourceParent, const QSet<pid_t> &expandedPids)
{
    const int rows = this->m_treeModel->rowCount(sourceParent);
    for (int r = 0; r < rows; ++r)
    {
        const QModelIndex srcIdx = this->m_treeModel->index(r, OS::ProcessTreeModel::ColPid, sourceParent);
        if (!srcIdx.isValid())
            continue;

        const pid_t pid = static_cast<pid_t>(this->m_treeModel->data(srcIdx, Qt::UserRole).toLongLong());
        const QModelIndex proxyIdx = this->m_treeProxy->mapFromSource(srcIdx);
        if (proxyIdx.isValid() && expandedPids.contains(pid))
            this->m_treeView->expand(proxyIdx);

        this->restoreExpandedTreePids(srcIdx, expandedPids);
    }
}

void ProcessesWidget::restoreTreeStateDeferred(const QSet<pid_t> &expandedPids,
                                               const QList<pid_t> &treeSelection,
                                               pid_t treeCurrentPid,
                                               int treeScroll)
{
    // Defer restoration until the proxy/view settle after model reset/sort.
    QTimer::singleShot(0, this, [this, expandedPids, treeSelection, treeCurrentPid, treeScroll]()
    {
        this->restoreExpandedTreePids(QModelIndex(), expandedPids);

        if (QItemSelectionModel *sel = this->m_treeView->selectionModel())
        {
            sel->clearSelection();
            for (pid_t pid : treeSelection)
            {
                const QModelIndex src = this->m_treeModel->IndexForPid(pid);
                const QModelIndex proxy = this->m_treeProxy->mapFromSource(src);
                if (proxy.isValid())
                    sel->select(proxy, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }

            if (treeCurrentPid > 0)
            {
                const QModelIndex src = this->m_treeModel->IndexForPid(treeCurrentPid);
                const QModelIndex proxy = this->m_treeProxy->mapFromSource(src);
                if (proxy.isValid())
                    sel->setCurrentIndex(proxy, QItemSelectionModel::NoUpdate);
            }
        }

        if (QScrollBar *sb = this->m_treeView->verticalScrollBar())
            sb->setValue(treeScroll);
    });
}

QList<pid_t> ProcessesWidget::selectedPids() const
{
    QList<pid_t> pids;
    if (!this->m_treeViewMode)
    {
        const QModelIndexList rows = this->ui->tableView->selectionModel()->selectedRows(OS::ProcessModel::ColPid);
        pids.reserve(rows.size());
        for (const QModelIndex &proxyIdx : rows)
        {
            const QModelIndex srcIdx = this->m_proxy->mapToSource(proxyIdx);
            const QVariant v = this->m_model->data(srcIdx, Qt::UserRole);
            pids.append(static_cast<pid_t>(v.toLongLong()));
        }
    } else if (this->m_treeView && this->m_treeView->selectionModel())
    {
        const QModelIndexList rows = this->m_treeView->selectionModel()->selectedRows(OS::ProcessTreeModel::ColPid);
        pids.reserve(rows.size());
        for (const QModelIndex &proxyIdx : rows)
        {
            const QModelIndex srcIdx = this->m_treeProxy->mapToSource(proxyIdx);
            const QVariant v = this->m_treeModel->data(srcIdx, Qt::UserRole);
            pids.append(static_cast<pid_t>(v.toLongLong()));
        }
    }
    return pids;
}

QList<OS::Process> ProcessesWidget::selectedProcesses() const
{
    const QList<pid_t> pids = this->selectedPids();
    if (pids.isEmpty())
        return {};

    const QList<OS::Process> &all = this->m_lastProcessSnapshot.isEmpty()
                                    ? this->m_model->GetProcesses()
                                    : this->m_lastProcessSnapshot;
    QHash<pid_t, const OS::Process *> byPid;
    byPid.reserve(all.size());
    for (const OS::Process &proc : all)
        byPid.insert(proc.PID, &proc);

    QList<OS::Process> selected;
    selected.reserve(pids.size());
    for (pid_t pid : pids)
    {
        const auto it = byPid.constFind(pid);
        if (it != byPid.cend() && it.value())
            selected.append(*it.value());
    }
    return selected;
}

void ProcessesWidget::sendSignalToSelected(int signal)
{
    const QList<pid_t> pids = this->selectedPids();
    if (pids.isEmpty())
        return;
    const QList<OS::Process> selected = this->selectedProcesses();

    QStringList pidStrings;
    pidStrings.reserve(pids.size());
    for (pid_t pid : pids)
        pidStrings << QString::number(pid);

    const QString signalLabel = OS::ProcessHelper::GetSignalName(signal);
    const QString signalText = signalLabel.isEmpty() ? QString::number(signal) : signalLabel;

    QString body;
    if (pids.size() == 1)
    {
        body = tr("You are about to send signal %1 to process PID %2.\n\n"
                  "Do you want to continue?")
                   .arg(signalText, pidStrings.first());
    } else
    {
        body = tr("You are about to send signal %1 to %2 selected processes.\n"
                  "This will affect all selected processes.\n\n"
                  "PIDs: %3\n\n"
                  "Do you want to continue?")
                   .arg(signalText, QString::number(pids.size()), pidStrings.join(", "));
    }

    if (!CFG->IsSuperuser)
    {
        bool targetsOtherUser = false;
        QStringList otherUsers;
        for (const OS::Process &proc : selected)
        {
            if (proc.UID == CFG->EUID)
                continue;
            targetsOtherUser = true;
            if (!proc.User.isEmpty() && !otherUsers.contains(proc.User))
                otherUsers.append(proc.User);
        }

        if (targetsOtherUser)
        {
            const QString userHint = otherUsers.isEmpty()
                                     ? QString()
                                     : tr("\nTarget owners: %1").arg(otherUsers.join(", "));
            body += tr("\n\nWarning: one or more selected processes are owned by another user. "
                       "This application is running without superuser privileges, so this signal will most likely be rejected and nothing will happen.")
                    + userHint;
        }
    }

    const QMessageBox::StandardButton answer = QMessageBox::warning(this, tr("Confirm Signal"), body, QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    QStringList errors;
    for (pid_t pid : pids)
    {
        QString err;
        if (!OS::ProcessHelper::SendSignal(pid, signal, err))
        {
            LOG_WARN(err);
            errors << err;
        } else
        {
            LOG_INFO(QString("Sent %1 to PID %2").arg(OS::ProcessHelper::GetSignalName(signal)).arg(pid));
        }
    }

    if (!errors.isEmpty())
    {
        QMessageBox::warning(this, tr("Signal failed"), errors.join('\n'));
    }
}

void ProcessesWidget::reniceSelected()
{
    const QList<pid_t> pids = this->selectedPids();
    if (pids.isEmpty())
        return;

    bool ok;
    const int nice = QInputDialog::getInt(this, tr("Change priority"), tr("Nice value (-20 = highest priority, 19 = lowest):"), 0, -20, 19, 1, &ok);
    if (!ok)
        return;

    QStringList errors;
    for (pid_t pid : pids)
    {
        QString err;
        if (!OS::ProcessHelper::Renice(pid, nice, err))
        {
            LOG_WARN(err);
            errors << err;
        } else
        {
            LOG_INFO(QString("Reniced PID %1 to nice=%2").arg(pid).arg(nice));
        }
    }

    if (!errors.isEmpty())
    {
        QMessageBox::warning(this, tr("Renice failed"), errors.join('\n'));
    }
}

QString ProcessesWidget::findTerminalExecutable()
{
    static const QStringList terminalCandidates {
        "xdg-terminal-exec",
        "x-terminal-emulator",
        "kgx",
        "gnome-terminal",
        "konsole",
        "xfce4-terminal",
        "mate-terminal",
        "lxterminal",
        "tilix",
        "kitty",
        "alacritty",
        "urxvt",
        "terminator",
        "xterm"
    };
    static const QStringList trustedPrefixes {
        // FHS:
        "/usr/bin/",
        "/bin/",
        "/sbin/",
        "/usr/sbin/",
        // NixOS/Home-manager:
        "/nix/store/"
    };

    for (const QString &candidate : terminalCandidates)
    {
        const QString exe = QStandardPaths::findExecutable(candidate);
        if (!exe.isEmpty())
        {
            const QString canonical = QFileInfo(exe).canonicalFilePath();
            if (canonical.isEmpty())
                continue;

            for (const QString &prefix : trustedPrefixes)
            {
                if (canonical.startsWith(prefix))
                    return canonical;
            }
        }
    }

    return {};
}

// ── Windows 7 ─────────────────────────────────────────────────────────────────

void ProcessesWidget::setupWin7()
{
    // Windows 7 has no search box, toolbar, status line or tree view on this tab
    this->ui->searchLabel->hide();
    this->ui->searchEdit->hide();
    this->ui->runNewTaskButton->hide();
    this->ui->openTerminalButton->hide();
    this->ui->statusLabel->hide();
    this->setTreeViewMode(false);
    QTableView *tv = this->ui->tableView;
    tv->setAlternatingRowColors(false);
    tv->setSelectionMode(QAbstractItemView::SingleSelection);
    tv->setWordWrap(false);
    // Tab leaves the list (and Ctrl+Tab changes the tab) as on Windows 7,
    // instead of moving between cells
    tv->setTabKeyNavigation(false);
    tv->horizontalHeader()->setHighlightSections(false);
    // 17 px rows on Windows 7 with its 16 px font line
    tv->verticalHeader()->setDefaultSectionSize(tv->fontMetrics().height() + 2);
    Win7::ShowColumnLines(tv, tv->horizontalHeader());
    // The hidden search row keeps the height of its spacer: drop it
    for (int i = 0; i < this->ui->toolbarLayout->count(); ++i)
        if (QSpacerItem *spacer = this->ui->toolbarLayout->itemAt(i)->spacerItem())
            spacer->changeSize(0, 0, QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->ui->toolbarLayout->setSpacing(0);
    if (QVBoxLayout *vl = qobject_cast<QVBoxLayout *>(this->layout()))
        Win7::SetPageMargins(vl, this);

    // Bottom row: "Show processes from all users" and End Process. Like a
    // Windows 7 standard user it starts as a shield button; once used it
    // becomes the check box an administrator sees.
    auto *bar = new QHBoxLayout();
    Win7::SetButtonRowSpacing(bar, this);
    this->m_allUsersButton = new Win7::ShieldButton(tr("&Show processes from all users"), this);
    this->m_allUsersCheck = new QCheckBox(tr("&Show processes from all users"), this);
    this->m_endProcessButton = new QPushButton(tr("&End Process"), this);
    bar->addWidget(this->m_allUsersButton);
    bar->addWidget(this->m_allUsersCheck);
    bar->addStretch(1);
    bar->addWidget(this->m_endProcessButton);
    if (QVBoxLayout *vl = qobject_cast<QVBoxLayout *>(this->layout()))
        vl->addLayout(bar);

    connect(this->m_allUsersButton, &QPushButton::clicked, this, [this]()
    {
        this->setShowOtherUsersProcesses(true);
        this->updateAllUsersControls();
    });
    connect(this->m_allUsersCheck, &QCheckBox::toggled, this, [this](bool checked)
    {
        if (checked != this->m_proxy->ShowOtherUsersProcs)
            this->setShowOtherUsersProcesses(checked);
    });
    connect(this->m_endProcessButton, &QPushButton::clicked, this, &ProcessesWidget::endSelectedProcess);
    connect(tv->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]()
    {
        this->m_endProcessButton->setEnabled(!this->selectedPids().isEmpty());
        emit this->selectionChanged();
    });
    this->m_endProcessButton->setEnabled(false);
    this->updateAllUsersControls();
}

void ProcessesWidget::updateAllUsersControls()
{
    const bool all = this->m_proxy->ShowOtherUsersProcs;
    // The check box stays once it has been shown in this session
    this->m_allUsersCheckMode = this->m_allUsersCheckMode || all;
    this->m_allUsersButton->setVisible(!this->m_allUsersCheckMode);
    this->m_allUsersCheck->setVisible(this->m_allUsersCheckMode);
    const QSignalBlocker blocker(this->m_allUsersCheck);
    this->m_allUsersCheck->setChecked(all);
}

void ProcessesWidget::endSelectedProcess()
{
    const QList<OS::Process> selected = this->selectedProcesses();
    if (selected.isEmpty())
        return;
    if (Win7::ProcessActions::EndProcess(this, selected.first().PID, selected.first().Name, selected.first().StartTimeTicks))
        QTimer::singleShot(500, this, &ProcessesWidget::RefreshNow);
}

void ProcessesWidget::SetDetailsPageMode()
{
    this->m_persistSettings = false;
    this->m_tableHeaderPersistenceEnabled = false;
    this->m_allUsersButton->hide();
    this->m_allUsersCheck->hide();
    this->m_endProcessButton->hide();

    // Every user's processes, as the Windows 11 Details page lists them
    this->m_proxy->ShowOtherUsersProcs = true;
    this->m_model->SetShowOtherUsersProcs(true);
    this->m_proxy->ApplyFilters();
    // With their icons and Windows 11's names
    this->m_model->SetShowIcons(true);
    this->m_model->SetWin11Names(true);

    // The Windows 7 columns plus PID and State, which the Details page also
    // shows, at Windows 11's widths: Name 144, PID 48, Status 100, User name
    // 80, CPU 40 [TM11]; Memory fits its name, Description is as wide as on
    // Services. Windows 11 leaves the room right of them empty.
    QTableView *tv = this->ui->tableView;
    QHeaderView *hv = tv->horizontalHeader();
    const QVector<Win7::ColumnWidth> columns = {
        { OS::ProcessModel::ColName, 144 }, { OS::ProcessModel::ColPid, 48 }, { OS::ProcessModel::ColState, 100 },
        { OS::ProcessModel::ColUser, 80 }, { OS::ProcessModel::ColCpu, 40 }, { OS::ProcessModel::ColMemPrivate, 170 },
        { OS::ProcessModel::ColDescription, 500 } };
    for (int c = 0; c < OS::ProcessModel::ColCount; ++c)
        hv->setSectionHidden(c, true);
    for (int i = 0; i < columns.size(); ++i)
    {
        hv->setSectionHidden(columns.at(i).Section, false);
        hv->moveSection(hv->visualIndex(columns.at(i).Section), i);
        tv->setColumnWidth(columns.at(i).Section, Win7::Scaled(this, columns.at(i).Win7Width));
    }
    tv->sortByColumn(OS::ProcessModel::ColName, Qt::AscendingOrder);
    Win7::StopFittingColumns(tv);
}

void ProcessesWidget::SetFilterText(const QString &text)
{
    // The hidden search field filters both views
    this->ui->searchEdit->setText(text);
}

pid_t ProcessesWidget::SelectedPid() const
{
    const QList<pid_t> pids = this->selectedPids();
    return pids.isEmpty() ? 0 : pids.first();
}

void ProcessesWidget::EndSelectedProcess()
{
    this->endSelectedProcess();
}

void ProcessesWidget::RefreshNow()
{
    // Works while paused too (View > Refresh Now / F5)
    const bool paused = CFG->RefreshPaused;
    CFG->RefreshPaused = false;
    this->startRefresh();
    CFG->RefreshPaused = paused;
}

void ProcessesWidget::SetInterval(int ms)
{
    this->m_refreshTimer->setInterval(ms);
}

void ProcessesWidget::SelectColumns()
{
    using C = OS::ProcessModel;
    // Windows 7 entries first, in Windows 7 order, then values only Linux has
    const QList<Win7::SelectColumnsDialog::Column> columns =
    {
        { C::ColPid,            tr("PID (Process Identifier)") },
        { C::ColUser,           tr("User Name") },
        { C::ColCpu,            tr("CPU Usage") },
        { C::ColMemRss,         tr("Memory - Working Set") },
        { C::ColMemPrivate,     tr("Memory - Private Working Set") },
        { C::ColPriority,       tr("Base Priority") },
        { C::ColThreads,        tr("Threads") },
        { C::ColIoReads,        tr("I/O Read Bytes") },
        { C::ColIoWrites,       tr("I/O Write Bytes") },
        { C::ColCmdline,        tr("Command Line") },
        { C::ColDescription,    tr("Description") },
        { C::ColState,          tr("State") },
        { C::ColMemVirt,        tr("Memory - Virtual Size") },
        { C::ColMemShared,      tr("Memory - Shared") },
        { C::ColMemText,        tr("Memory - Code Size") },
        { C::ColMemData,        tr("Memory - Data Size") },
        { C::ColIoReadsPerSec,  tr("I/O Read Bytes per Second") },
        { C::ColIoWritesPerSec, tr("I/O Write Bytes per Second") },
        { C::ColNice,           tr("Nice") },
    };
    QHeaderView *hv = this->ui->tableView->horizontalHeader();
    if (!Win7::SelectColumnsDialog::Run(tr("Select Process Page Columns"),
                                        tr("Select the columns that will appear on the Process page of the Task Manager."),
                                        columns, hv, this))
        return;
    this->copyTableColumnsToTree();
    this->updateIOMetricsEnabledState();
    this->saveTableHeaderState();
    this->saveTreeHeaderState();
}

void ProcessesWidget::copyTableColumnsToTree()
{
    // TuxManager7 has no tree mode: the table decides which columns show
    if (!this->m_treeView)
        return;
    const QHeaderView *hv = this->ui->tableView->horizontalHeader();
    for (int col = 0; col < OS::ProcessModel::ColCount; ++col)
        this->m_treeView->setColumnHidden(col, hv->isSectionHidden(col));
}

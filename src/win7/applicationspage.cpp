/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
 * Windows 7 edition: Copyright (C) 2026 BuggingDev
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

#include "applicationspage.h"
#include "desktopwindows.h"
#include "processactions.h"
#include "win7views.h"
#include "../configuration.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace Win7;

namespace
{
    constexpr int UuidRole = Qt::UserRole;
}

ApplicationsPage::ApplicationsPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    SetPageMargins(layout, this);

    this->m_stack = new QStackedWidget(this);

    this->m_details = new QTreeWidget(this->m_stack);
    HeaderView::Install(this->m_details);
    this->m_details->setColumnCount(2);
    this->m_details->setHeaderLabels({ tr("Task"), tr("Status") });
    this->m_details->setRootIsDecorated(false);
    this->m_details->setUniformRowHeights(true);
    this->m_details->setAllColumnsShowFocus(true);
    this->m_details->setSelectionMode(QAbstractItemView::ExtendedSelection);
    this->m_details->setContextMenuPolicy(Qt::CustomContextMenu);
    this->m_details->setIconSize(QSize(16, 16));
    this->m_details->header()->setStretchLastSection(false);
    this->m_details->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->m_details->setColumnWidth(1, Scaled(this, 60));
    ShowColumnLines(this->m_details, this->m_details->header());
    // Windows 7: Task 272 px, Status 60 px (Task stretches here)
    FitColumnsWhenShown(this->m_details, this->m_details->header(), { { 0, 272 }, { 1, 60 } });
    // Sorted by Task, ascending; a click on a column header reverses it
    QHeaderView *taskHeader = this->m_details->header();
    taskHeader->setSectionsClickable(true);
    taskHeader->setSortIndicatorShown(true);
    taskHeader->setSortIndicator(0, Qt::AscendingOrder);
    connect(taskHeader, &QHeaderView::sortIndicatorChanged, this, [this]() { this->RefreshNow(); });

    this->m_icons = new QListWidget(this->m_stack);
    this->m_icons->setSelectionMode(QAbstractItemView::ExtendedSelection);
    this->m_icons->setContextMenuPolicy(Qt::CustomContextMenu);
    this->m_icons->setResizeMode(QListView::Adjust);
    this->m_icons->setMovement(QListView::Static);

    this->m_unavailable = new QLabel(tr("The list of open windows needs KDE Plasma (KWin) or a supported X11 window manager."), this->m_stack);
    this->m_unavailable->setAlignment(Qt::AlignCenter);
    this->m_unavailable->setWordWrap(true);

    this->m_stack->addWidget(this->m_details);
    this->m_stack->addWidget(this->m_icons);
    this->m_stack->addWidget(this->m_unavailable);
    layout->addWidget(this->m_stack, 1);

    auto *buttons = new QHBoxLayout();
    SetButtonRowSpacing(buttons, this);
    buttons->addStretch(1);
    this->m_endTask = new QPushButton(tr("&End Task"), this);
    this->m_switchTo = new QPushButton(tr("&Switch To"), this);
    this->m_newTask = new QPushButton(tr("&New Task..."), this);
    buttons->addWidget(this->m_endTask);
    buttons->addWidget(this->m_switchTo);
    buttons->addWidget(this->m_newTask);
    layout->addLayout(buttons);

    this->m_timer = new QTimer(this);
    this->m_timer->setInterval(1000);
    connect(this->m_timer, &QTimer::timeout, this, [this]() { if (!CFG->RefreshPaused) this->RefreshNow(); });
    auto *endTaskShortcut = new QShortcut(QKeySequence::Delete, this);
    endTaskShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(endTaskShortcut, &QShortcut::activated, this, &ApplicationsPage::endTask);
    connect(this->m_endTask, &QPushButton::clicked, this, &ApplicationsPage::endTask);
    connect(this->m_switchTo, &QPushButton::clicked, this, &ApplicationsPage::switchTo);
    connect(this->m_newTask, &QPushButton::clicked, this, &ApplicationsPage::newTaskRequested);
    connect(this->m_details, &QTreeWidget::itemDoubleClicked, this, &ApplicationsPage::switchTo);
    connect(this->m_icons, &QListWidget::itemDoubleClicked, this, &ApplicationsPage::switchTo);
    connect(this->m_details, &QTreeWidget::itemSelectionChanged, this, &ApplicationsPage::updateButtons);
    connect(this->m_icons, &QListWidget::itemSelectionChanged, this, &ApplicationsPage::updateButtons);
    connect(this->m_details, &QTreeWidget::customContextMenuRequested, this, &ApplicationsPage::contextMenu);
    connect(this->m_icons, &QListWidget::customContextMenuRequested, this, &ApplicationsPage::contextMenu);
    OpenKeyboardMenusAtSelection(this->m_details);
    OpenKeyboardMenusAtSelection(this->m_icons);
    connect(KWinCallback::Instance(), &KWinCallback::windowProcess, this, [this](const QString &uuid, qint64 pid)
    {
        if (uuid != this->m_pendingProcessQuery)
            return;
        this->m_pendingProcessQuery.clear();
        this->handleProcess(static_cast<pid_t>(pid));
    });

    this->SetViewMode(Details);
    this->updateButtons();
}

void ApplicationsPage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    if (active)
    {
        this->RefreshNow();
        this->m_timer->start();
    } else
    {
        this->m_timer->stop();
    }
}

void ApplicationsPage::SetInterval(int ms)
{
    this->m_timer->setInterval(qMax(500, ms));
}

void ApplicationsPage::SetViewMode(ViewMode mode)
{
    const QStringList selected = this->selectedUuids();
    this->m_viewMode = mode;
    if (mode == Details)
    {
        this->m_stack->setCurrentWidget(this->m_details);
    } else
    {
        const bool large = mode == LargeIcons;
        this->m_icons->setViewMode(large ? QListView::IconMode : QListView::ListMode);
        this->m_icons->setIconSize(large ? QSize(32, 32) : QSize(16, 16));
        this->m_icons->setGridSize(large ? QSize(110, 64) : QSize());
        this->m_icons->setWordWrap(large);
        this->m_icons->setFlow(large ? QListView::LeftToRight : QListView::TopToBottom);
        this->m_icons->setWrapping(true);
        this->m_stack->setCurrentWidget(this->m_icons);
    }
    this->RefreshNow();
    if (mode == Details)
    {
        for (int i = 0; i < this->m_details->topLevelItemCount(); ++i)
        {
            auto *item = this->m_details->topLevelItem(i);
            item->setSelected(selected.contains(item->data(0, UuidRole).toString()));
        }
    } else
    {
        for (int i = 0; i < this->m_icons->count(); ++i)
        {
            auto *item = this->m_icons->item(i);
            item->setSelected(selected.contains(item->data(UuidRole).toString()));
        }
    }
    emit this->viewModeChanged(mode);
}

void ApplicationsPage::RefreshNow()
{
    QList<WindowEntry> windows;
    if (!DesktopWindows::List(windows))
    {
        this->m_stack->setCurrentWidget(this->m_unavailable);
        this->updateButtons();
        return;
    }
    if (this->m_stack->currentWidget() == this->m_unavailable)
        this->m_stack->setCurrentWidget(this->m_viewMode == Details ? static_cast<QWidget *>(this->m_details) : this->m_icons);

    const QStringList selected = this->selectedUuids();
    if (!this->m_ownCaption.isEmpty())
        windows.removeIf([this](const WindowEntry &w) { return !w.Uuid.startsWith(QLatin1String("x11:")) && w.Caption == this->m_ownCaption; });
    const bool byStatus = this->m_details->header()->sortIndicatorSection() == 1;
    const bool descending = this->m_details->header()->sortIndicatorOrder() == Qt::DescendingOrder;
    std::stable_sort(windows.begin(), windows.end(), [descending, byStatus](const WindowEntry &a, const WindowEntry &b)
    {
        if (byStatus && a.Responding != b.Responding)
            return descending ? a.Responding : b.Responding;
        const int order = QString::localeAwareCompare(a.Caption, b.Caption);
        return descending ? order > 0 : order < 0;
    });

    if (this->m_viewMode == Details)
    {
        // Update in place so the selection and scroll position survive.
        while (this->m_details->topLevelItemCount() > windows.size())
            delete this->m_details->takeTopLevelItem(this->m_details->topLevelItemCount() - 1);
        for (int i = 0; i < windows.size(); ++i)
        {
            QTreeWidgetItem *item = this->m_details->topLevelItem(i);
            if (!item)
                item = new QTreeWidgetItem(this->m_details);
            const WindowEntry &w = windows.at(i);
            if (item->data(0, UuidRole).toString() != w.Uuid)
            {
                item->setData(0, UuidRole, w.Uuid);
                item->setIcon(0, w.Icon);
                item->setSelected(selected.contains(w.Uuid));
            }
            if (item->text(0) != w.Caption)
                item->setText(0, w.Caption);
            item->setText(1, w.Responding ? tr("Running") : tr("Not Responding"));
        }
    } else
    {
        while (this->m_icons->count() > windows.size())
            delete this->m_icons->takeItem(this->m_icons->count() - 1);
        for (int i = 0; i < windows.size(); ++i)
        {
            QListWidgetItem *item = this->m_icons->item(i);
            if (!item)
            {
                item = new QListWidgetItem();
                this->m_icons->addItem(item);
            }
            const WindowEntry &w = windows.at(i);
            if (item->data(UuidRole).toString() != w.Uuid)
            {
                item->setData(UuidRole, w.Uuid);
                item->setIcon(w.Icon);
                item->setSelected(selected.contains(w.Uuid));
            }
            if (item->text() != w.Caption)
                item->setText(w.Caption);
        }
    }
    this->updateButtons();
}

QStringList ApplicationsPage::selectedUuids() const
{
    QStringList uuids;
    if (this->m_stack->currentWidget() == this->m_unavailable)
        return uuids;
    if (this->m_viewMode == Details)
    {
        for (int i = 0; i < this->m_details->topLevelItemCount(); ++i)
            if (this->m_details->topLevelItem(i)->isSelected())
                uuids << this->m_details->topLevelItem(i)->data(0, UuidRole).toString();
    } else
    {
        for (int i = 0; i < this->m_icons->count(); ++i)
            if (this->m_icons->item(i)->isSelected())
                uuids << this->m_icons->item(i)->data(UuidRole).toString();
    }
    return uuids;
}

QString ApplicationsPage::selectedUuid() const
{
    const QStringList uuids = this->selectedUuids();
    return uuids.isEmpty() ? QString() : uuids.first();
}

void ApplicationsPage::updateButtons()
{
    const bool any = !this->selectedUuid().isEmpty();
    this->m_endTask->setEnabled(any);
    this->m_switchTo->setEnabled(any);
    emit this->selectionChanged();
}

void ApplicationsPage::endTask()
{
    DesktopWindows::Run(DesktopWindows::Close, this->selectedUuids());
    QTimer::singleShot(400, this, &ApplicationsPage::RefreshNow);
}

void ApplicationsPage::TileHorizontally() { DesktopWindows::Run(DesktopWindows::TileHorizontal, this->selectedUuids()); }
void ApplicationsPage::TileVertically()   { DesktopWindows::Run(DesktopWindows::TileVertical, this->selectedUuids()); }
void ApplicationsPage::Minimize()         { DesktopWindows::Run(DesktopWindows::Minimize, this->selectedUuids()); }
void ApplicationsPage::Maximize()         { DesktopWindows::Run(DesktopWindows::Maximize, this->selectedUuids()); }
void ApplicationsPage::Cascade()          { DesktopWindows::Run(DesktopWindows::Cascade, this->selectedUuids()); }
void ApplicationsPage::BringToFront()     { DesktopWindows::Run(DesktopWindows::Front, this->selectedUuids()); }

void ApplicationsPage::handleProcess(pid_t pid)
{
    if (this->m_dumpRequested)
        ProcessActions::CreateDump(this, pid);
    else
        emit this->goToProcessRequested(pid);
}

void ApplicationsPage::queryProcess(bool dump)
{
    this->m_pendingProcessQuery.clear();
    this->m_dumpRequested = dump;
    QString uuid = this->selectedUuid();
    if (uuid.isEmpty())
        return;
    if (uuid.startsWith(QLatin1String("x11:")))
    {
        const auto pid = DesktopWindows::ProcessId(uuid);
        if (pid > 0)
            this->handleProcess(static_cast<pid_t>(pid));
        return;
    }
    uuid.remove(QLatin1Char('{')).remove(QLatin1Char('}'));
    this->m_pendingProcessQuery = uuid.toLower();
    KWinWindows::QueryProcess(uuid);
}

void ApplicationsPage::switchTo()
{
    const QString uuid = this->selectedUuid();
    if (uuid.isEmpty())
        return;
    DesktopWindows::Run(DesktopWindows::Activate, { uuid });
    emit this->switchedTo();
}

void ApplicationsPage::contextMenu(const QPoint &pos)
{
    QWidget *view = this->m_viewMode == Details ? static_cast<QWidget *>(this->m_details) : this->m_icons;
    QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(view);
    const QPoint globalPos = (area ? area->viewport() : view)->mapToGlobal(pos);
    const bool onItem = this->m_viewMode == Details ? this->m_details->itemAt(pos) != nullptr
                                                    : this->m_icons->itemAt(pos) != nullptr;
    const int selected = this->selectedUuids().size();

    QMenu menu(this);
    if (!onItem || selected == 0)
    {
        // Empty space: New Task and the view modes (as in the classic Task Manager)
        menu.addAction(tr("&New Task (Run...)"), this, &ApplicationsPage::newTaskRequested);
        menu.addSeparator();
        const struct { const char *label; ViewMode mode; } modes[] =
        {
            { QT_TR_NOOP("Lar&ge Icons"), LargeIcons },
            { QT_TR_NOOP("S&mall Icons"), SmallIcons },
            { QT_TR_NOOP("&Details"), Details },
        };
        for (const auto &m : modes)
        {
            QAction *a = menu.addAction(tr(m.label));
            a->setCheckable(true);
            a->setChecked(this->m_viewMode == m.mode);
            const ViewMode mode = m.mode;
            connect(a, &QAction::triggered, this, [this, mode]() { this->SetViewMode(mode); });
        }
        menu.exec(globalPos);
        return;
    }

    // Windows 7: Switch To, Bring To Front, Minimize, Maximize, End Task, Go To Process;
    // with several tasks selected the classic tile and cascade commands too
    QAction *switchAct = menu.addAction(tr("&Switch To"), this, &ApplicationsPage::switchTo);
    menu.setDefaultAction(switchAct);
    menu.addAction(tr("&Bring To Front"), this, &ApplicationsPage::BringToFront);
    menu.addSeparator();
    menu.addAction(tr("&Minimize"), this, &ApplicationsPage::Minimize);
    menu.addAction(tr("Ma&ximize"), this, &ApplicationsPage::Maximize);
    menu.addAction(tr("&Cascade"), this, &ApplicationsPage::Cascade)->setEnabled(selected > 1);
    menu.addAction(tr("Tile &Horizontally"), this, &ApplicationsPage::TileHorizontally)->setEnabled(selected > 1);
    menu.addAction(tr("Tile &Vertically"), this, &ApplicationsPage::TileVertically)->setEnabled(selected > 1);
    menu.addSeparator();
    menu.addAction(tr("&End Task"), this, &ApplicationsPage::endTask);
    const bool hasProcess = selected == 1 && (!this->selectedUuid().startsWith(QLatin1String("x11:"))
                                              || DesktopWindows::ProcessId(this->selectedUuid()) > 0);
    menu.addAction(tr("Create Dump &File"), this, [this]() { this->queryProcess(true); })->setEnabled(hasProcess);
    menu.addAction(tr("&Go To Process"), this, [this]() { this->queryProcess(false); })->setEnabled(hasProcess);
    menu.exec(globalPos);
}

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

#include "mainwindow.h"
#include "aboutdialog.h"
#include "configuration.h"
#include "metrics.h"
#include "runtaskdialog.h"
#include "win7/applicationspage.h"
#include "win7/apptheme.h"
#include "win7/kwinwindows.h"
#include "win7/networkingpage.h"
#include "win7/performancepage.h"
#include "win7/selectcolumnsdialog.h"
#include "win7/userspage.h"
#include "win7/win7views.h"
#include "win7/win7widgets.h"
#include "win11/shell.h"

#include <QActionGroup>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QScreen>
#include <QSettings>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
    const char HELP_URL[] = "https://github.com/BuggingDev/TuxManager7#readme";

    // View > Update Speed (see docs/windows7.md for the sources)
    constexpr int SPEED_HIGH_MS = 500;
    constexpr int SPEED_NORMAL_MS = 1000;
    constexpr int SPEED_LOW_MS = 4000;

    // The layout in use, remembered in QSettings Win7/Layout
    const char LAYOUT_KEY[] = "Layout";
    const char LAYOUT_WIN7[] = "Windows7";
    const char LAYOUT_WIN11[] = "Windows11";
    // Each layout keeps its own window size; renamed when the Windows 11
    // layout took Windows 11's own size
    const char SIZE_WIN7[] = "Win7Size";
    const char SIZE_WIN11[] = "Win11WindowSize";

    int countProcesses()
    {
        int count = 0;
        const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &e : entries)
            if (!e.isEmpty() && e.at(0).isDigit())
                ++count;
        return count;
    }
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
    , m_processRefreshService(new OS::ProcessRefreshService(this))
{
    this->setWindowTitle(tr("Windows Task Manager"));
    this->setWindowIcon(QIcon::fromTheme(QStringLiteral("utilities-system-monitor"), QIcon(QStringLiteral(":/tux_manager_256.ico"))));

    // The meters, graphs, status bar and tray icon need CPU and memory all the
    // time; everything else is sampled only while the Resource Monitor is open.
    Metrics *metrics = Metrics::Get();
    metrics->SetSwapSamplingEnabled(false);
    metrics->SetDiskSamplingEnabled(false);
    metrics->SetNetworkSamplingEnabled(false);
    metrics->SetGpuSamplingEnabled(false);
    metrics->SetActive(true);

    this->m_tabs = new QTabWidget(this);
    // All six tabs stay visible, as on Windows 7: the window is never
    // narrower than the tab row
    this->m_tabs->setUsesScrollButtons(false);
    // The classic strip has short, tightly spaced tabs. Leave the desktop
    // font size and palette alone, including under high DPI and dark themes.
    this->m_tabs->tabBar()->setStyleSheet(QStringLiteral(
        "QTabBar::tab { padding: 2px 6px; border: 1px solid palette(mid);"
        " background: palette(button); margin-top: 2px; }"
        "QTabBar::tab:selected { background: palette(base); margin-top: 0;"
        " border-bottom-color: palette(base); }"
        "QTabBar::tab:hover:!selected { background: palette(light); }"));
    this->m_applications = new Win7::ApplicationsPage(this->m_tabs);
    this->m_applications->SetOwnWindowCaption(this->windowTitle());
    this->m_processes = new ProcessesWidget(this->m_processRefreshService, this->m_tabs);
    this->m_services = new ServicesWidget(this->m_tabs, false);
    this->m_performance = new Win7::PerformancePage(this->m_tabs);
    this->m_networking = new Win7::NetworkingPage(this->m_tabs);
    this->m_users = new Win7::UsersPage(this->m_tabs);
    this->m_tabs->addTab(this->m_applications, tr("Applications"));
    this->m_tabs->addTab(this->m_processes, tr("Processes"));
    this->m_tabs->addTab(this->m_services, tr("Services"));
    this->m_tabs->addTab(this->m_performance, tr("Performance"));
    this->m_tabs->addTab(this->m_networking, tr("Networking"));
    this->m_tabs->addTab(this->m_users, tr("Users"));

    // Windows 7: the tab control is 5 px from the window edges
    this->m_win7Central = new QWidget(this);
    auto *layout = new QVBoxLayout(this->m_win7Central);
    layout->setContentsMargins(5, 6, 5, 5);
    layout->addWidget(this->m_tabs);
    // The Windows 11 layout goes next to it; the hidden one takes no room
    auto *central = new QWidget(this);
    auto *layouts = new QVBoxLayout(central);
    layouts->setContentsMargins(0, 0, 0, 0);
    layouts->setSpacing(0);
    layouts->addWidget(this->m_win7Central);
    this->setCentralWidget(central);

    this->setStatusBar(new Win7::StatusBar(this));
    this->createMenus();
    this->createStatusBar();
    this->createTrayIcon();
    this->loadSettings();

    connect(this->m_tabs, &QTabWidget::currentChanged, this, [this](int index)
    {
        CFG->ActiveTab = index;
        this->updateTabActivity(index);
        this->updateMenusForTab(index);
    });
    connect(this->m_applications, &Win7::ApplicationsPage::newTaskRequested, this, &MainWindow::runNewTask);
    connect(this->m_applications, &Win7::ApplicationsPage::switchedTo, this, [this]()
    {
        if (this->m_minimizeOnUse->isChecked())
            this->showMinimized();
    });
    connect(this->m_applications, &Win7::ApplicationsPage::selectionChanged, this, &MainWindow::updateWindowsMenu);
    connect(this->m_applications, &Win7::ApplicationsPage::viewModeChanged, this, [this](Win7::ApplicationsPage::ViewMode mode)
    {
        this->m_largeIcons->setChecked(mode == Win7::ApplicationsPage::LargeIcons);
        this->m_smallIcons->setChecked(mode == Win7::ApplicationsPage::SmallIcons);
        this->m_details->setChecked(mode == Win7::ApplicationsPage::Details);
    });
    connect(this->m_applications, &Win7::ApplicationsPage::goToProcessRequested, this, &MainWindow::goToProcess);
    connect(this->m_processes, &ProcessesWidget::goToServiceRequested, this, [this](const QString &service)
    {
        this->m_tabs->setCurrentIndex(TabServices);
        this->m_services->SelectService(service);
    });
    connect(this->m_services, &ServicesWidget::servicesWindowRequested, this, &MainWindow::showServicesWindow);
    connect(this->m_services, &ServicesWidget::goToProcessRequested, this, &MainWindow::goToProcess);
    connect(this->m_performance, &Win7::PerformancePage::resourceMonitorRequested, this, &MainWindow::showResourceMonitor);
    connect(metrics, &Metrics::updated, this, &MainWindow::onMetrics);

    // Double-click on the free space hides or brings back menus, tabs and status bar
    this->m_tabs->installEventFilter(this);
    this->m_performance->installEventFilter(this);
    this->m_networking->installEventFilter(this);

    if (!CFG->WindowGeometry.isEmpty())
    {
        this->restoreGeometry(CFG->WindowGeometry);
    } else
    {
        // Windows 7 opens with a 396 x 421 px client area; this one is at
        // least as wide as the six tabs need and keeps that shape
        const QSize minimum = this->minimumSizeHint();
        const int width = qMax(Win7::Scaled(this, 396), minimum.width());
        const int height = qMax(qRound(width * 421.0 / 396.0), minimum.height());
        this->resize(width, height);
    }
    const int tab = qBound(0, CFG->ActiveTab, this->m_tabs->count() - 1);
    this->m_tabs->setCurrentIndex(tab);
    this->updateMenusForTab(tab);
    this->updateWindowsMenu();
    this->onMetrics();

    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    const bool win11 = s.value(QLatin1String(LAYOUT_KEY)).toString() == QLatin1String(LAYOUT_WIN11);
    s.endGroup();
    this->setLayoutMode(win11, true);
}

MainWindow::~MainWindow()
{
    delete this->m_resourceMonitorWindow;
    delete this->m_servicesWindow;
}

// ── Menus ─────────────────────────────────────────────────────────────────────

void MainWindow::createMenus()
{
    QMenuBar *bar = this->menuBar();

    QMenu *file = bar->addMenu(tr("&File"));
    file->addAction(tr("&New Task (Run...)"), this, &MainWindow::runNewTask);
    file->addSeparator();
    file->addAction(tr("E&xit Task Manager"), this, &QWidget::close);

    QMenu *options = bar->addMenu(tr("&Options"));
    this->m_alwaysOnTop = options->addAction(tr("&Always On Top"));
    this->m_minimizeOnUse = options->addAction(tr("&Minimize On Use"));
    this->m_hideWhenMinimized = options->addAction(tr("&Hide When Minimized"));
    this->m_showFullAccountName = options->addAction(tr("Show &Full Account Name"));
    this->m_tabAlwaysActive = options->addAction(tr("&Tab Always Active"));
    for (QAction *a : { this->m_alwaysOnTop, this->m_minimizeOnUse, this->m_hideWhenMinimized,
                        this->m_showFullAccountName, this->m_tabAlwaysActive })
        a->setCheckable(true);
    connect(this->m_alwaysOnTop, &QAction::toggled, this, [this](bool on)
    {
        if (this->m_trayAlwaysOnTop && this->m_trayAlwaysOnTop->isChecked() != on)
            this->m_trayAlwaysOnTop->setChecked(on);
        this->applyAlwaysOnTop();
    });
    connect(this->m_showFullAccountName, &QAction::toggled, this->m_users, &Win7::UsersPage::SetFullAccountName);
    connect(this->m_tabAlwaysActive, &QAction::toggled, this->m_networking, &Win7::NetworkingPage::SetAlwaysActive);

    QMenu *view = bar->addMenu(tr("&View"));
    QAction *refresh = view->addAction(tr("&Refresh Now"), this, &MainWindow::refreshNow);
    refresh->setShortcut(QKeySequence(Qt::Key_F5));
    this->addAction(refresh);   // F5 works in the Windows 11 layout too, which has no menu bar
    QMenu *speed = view->addMenu(tr("&Update Speed"));
    auto *speedGroup = new QActionGroup(this);
    this->m_speedHigh = speed->addAction(tr("&High"));
    this->m_speedNormal = speed->addAction(tr("&Normal"));
    this->m_speedLow = speed->addAction(tr("&Low"));
    this->m_speedPaused = speed->addAction(tr("&Paused"));
    for (QAction *a : { this->m_speedHigh, this->m_speedNormal, this->m_speedLow, this->m_speedPaused })
    {
        a->setCheckable(true);
        speedGroup->addAction(a);
    }
    connect(this->m_speedHigh, &QAction::triggered, this, [this]() { this->setUpdateSpeed(SPEED_HIGH_MS, false); });
    connect(this->m_speedNormal, &QAction::triggered, this, [this]() { this->setUpdateSpeed(SPEED_NORMAL_MS, false); });
    connect(this->m_speedLow, &QAction::triggered, this, [this]() { this->setUpdateSpeed(SPEED_LOW_MS, false); });
    connect(this->m_speedPaused, &QAction::triggered, this, [this]() { this->setUpdateSpeed(CFG->RefreshRateMs, true); });

    this->m_viewSeparator = view->addSeparator();
    auto *iconGroup = new QActionGroup(this);
    this->m_largeIcons = view->addAction(tr("Lar&ge Icons"));
    this->m_smallIcons = view->addAction(tr("S&mall Icons"));
    this->m_details = view->addAction(tr("&Details"));
    for (QAction *a : { this->m_largeIcons, this->m_smallIcons, this->m_details })
    {
        a->setCheckable(true);
        iconGroup->addAction(a);
    }
    connect(this->m_largeIcons, &QAction::triggered, this, [this]() { this->m_applications->SetViewMode(Win7::ApplicationsPage::LargeIcons); });
    connect(this->m_smallIcons, &QAction::triggered, this, [this]() { this->m_applications->SetViewMode(Win7::ApplicationsPage::SmallIcons); });
    connect(this->m_details, &QAction::triggered, this, [this]() { this->m_applications->SetViewMode(Win7::ApplicationsPage::Details); });

    this->m_selectColumns = view->addAction(tr("&Select Columns..."), this, &MainWindow::selectColumns);

    QMenu *cpuHistory = view->addMenu(tr("&CPU History"));
    this->m_cpuHistoryMenu = cpuHistory->menuAction();
    auto *cpuGroup = new QActionGroup(this);
    this->m_oneGraphAll = cpuHistory->addAction(tr("&One Graph, All CPUs"));
    this->m_oneGraphPerCpu = cpuHistory->addAction(tr("One Graph &Per CPU"));
    for (QAction *a : { this->m_oneGraphAll, this->m_oneGraphPerCpu })
    {
        a->setCheckable(true);
        cpuGroup->addAction(a);
    }
    connect(this->m_oneGraphAll, &QAction::triggered, this, [this]() { this->m_performance->SetOneGraphPerCpu(false); });
    connect(this->m_oneGraphPerCpu, &QAction::triggered, this, [this]() { this->m_performance->SetOneGraphPerCpu(true); });
    this->m_showKernelTimes = view->addAction(tr("&Show Kernel Times"));
    this->m_showKernelTimes->setCheckable(true);
    connect(this->m_showKernelTimes, &QAction::toggled, this->m_performance, &Win7::PerformancePage::SetShowKernelTimes);

    QMenu *adapterHistory = view->addMenu(tr("Network Adapter &History"));
    this->m_adapterHistoryMenu = adapterHistory->menuAction();
    this->m_bytesSent = adapterHistory->addAction(tr("Bytes &Sent"));
    this->m_bytesReceived = adapterHistory->addAction(tr("Bytes &Received"));
    this->m_bytesTotal = adapterHistory->addAction(tr("Bytes &Total"));
    for (QAction *a : { this->m_bytesSent, this->m_bytesReceived, this->m_bytesTotal })
    {
        a->setCheckable(true);
        connect(a, &QAction::toggled, this, [this]()
        {
            this->m_networking->SetHistory(this->m_bytesSent->isChecked(), this->m_bytesReceived->isChecked(),
                                           this->m_bytesTotal->isChecked());
        });
    }

    // Light or dark. Windows 7 had no dark mode; the names are Windows 11
    // Task Manager's App theme list [TM11]
    QMenu *theme = view->addMenu(tr("App &Theme"));
    auto *themeGroup = new QActionGroup(this);
    this->m_themeLight = theme->addAction(tr("&Light"));
    this->m_themeDark = theme->addAction(tr("&Dark"));
    this->m_themeSystem = theme->addAction(tr("Use &System Setting"));
    const QList<QAction *> themeActions = { this->m_themeLight, this->m_themeDark, this->m_themeSystem };
    for (int i = 0; i < themeActions.size(); ++i)
    {
        QAction *a = themeActions.at(i);
        a->setCheckable(true);
        a->setChecked(int(Win7::AppTheme::Instance()->CurrentMode()) == i);
        themeGroup->addAction(a);
        connect(a, &QAction::triggered, this, [i]() { Win7::AppTheme::Instance()->SetMode(Win7::AppTheme::Mode(i)); });
    }

    // The other layout: Windows 11's pages in Windows 7's look
    view->addSeparator();
    this->m_switchLayout = view->addAction(tr("Windows 11 &Layout"));
    this->m_switchLayout->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    this->addAction(this->m_switchLayout);
    connect(this->m_switchLayout, &QAction::triggered, this, [this]() { this->setLayoutMode(!this->m_win11); });

    // Only on the Applications tab, as in Windows
    this->m_windowsMenu = bar->addMenu(tr("&Windows"));
    this->m_windowsActions = {
        this->m_windowsMenu->addAction(tr("Tile &Horizontally"), this->m_applications, &Win7::ApplicationsPage::TileHorizontally),
        this->m_windowsMenu->addAction(tr("Tile &Vertically"), this->m_applications, &Win7::ApplicationsPage::TileVertically),
        this->m_windowsMenu->addAction(tr("&Minimize"), this->m_applications, &Win7::ApplicationsPage::Minimize),
        this->m_windowsMenu->addAction(tr("Ma&ximize"), this->m_applications, &Win7::ApplicationsPage::Maximize),
        this->m_windowsMenu->addAction(tr("&Cascade"), this->m_applications, &Win7::ApplicationsPage::Cascade),
        this->m_windowsMenu->addAction(tr("&Bring To Front"), this->m_applications, &Win7::ApplicationsPage::BringToFront),
    };

    QMenu *help = bar->addMenu(tr("&Help"));
    help->addAction(tr("Task Manager &Help Topics"), this, []() { QDesktopServices::openUrl(QUrl(QString::fromLatin1(HELP_URL))); });
    help->addSeparator();
    help->addAction(tr("&About Task Manager"), this, [this]() { AboutDialog(this).exec(); });
}

void MainWindow::updateMenusForTab(int index)
{
    const bool apps = index == TabApplications;
    const bool processes = index == TabProcesses;
    const bool performance = index == TabPerformance;
    const bool networking = index == TabNetworking;
    const bool users = index == TabUsers;

    this->m_windowsMenu->menuAction()->setVisible(apps);
    this->m_showFullAccountName->setVisible(users);
    this->m_tabAlwaysActive->setVisible(networking);
    this->m_largeIcons->setVisible(apps);
    this->m_smallIcons->setVisible(apps);
    this->m_details->setVisible(apps);
    this->m_selectColumns->setVisible(processes || networking || users);
    this->m_cpuHistoryMenu->setVisible(performance);
    this->m_showKernelTimes->setVisible(performance);
    this->m_adapterHistoryMenu->setVisible(networking);
    this->m_viewSeparator->setVisible(index != TabServices);
}

void MainWindow::updateWindowsMenu()
{
    const int selected = this->m_applications->SelectedCount();
    for (int i = 0; i < this->m_windowsActions.size(); ++i)
    {
        // Tile and Cascade need two windows; the rest one
        const bool arrange = i == 0 || i == 1 || i == 4;
        this->m_windowsActions.at(i)->setEnabled(arrange ? selected >= 2 : selected >= 1);
    }
}

void MainWindow::selectColumns()
{
    const int index = this->m_tabs->currentIndex();
    if (index == TabProcesses)
    {
        this->m_processes->SelectColumns();
        return;
    }
    QHeaderView *header = nullptr;
    QList<Win7::SelectColumnsDialog::Column> columns;
    if (index == TabNetworking)
    {
        header = this->m_networking->Header();
    } else if (index == TabUsers)
    {
        header = this->m_users->List()->header();
    }
    if (!header || !header->model())
        return;
    // Every column but the first (the name always stays)
    for (int section = 1; section < header->count(); ++section)
        columns.append({ section, header->model()->headerData(section, Qt::Horizontal).toString() });
    Win7::SelectColumnsDialog::Run(tr("Select Columns"), tr("Select the columns that will appear in the table."), columns, header, this);
}

// ── Status bar and notification area ──────────────────────────────────────────

void MainWindow::createStatusBar()
{
    // Windows 7: panes of 103 and 130 px, the last takes the rest
    QStatusBar *bar = this->statusBar();
    this->m_statusProcesses = new QLabel(this);
    this->m_statusCpu = new QLabel(this);
    this->m_statusMemory = new QLabel(this);
    for (QLabel *label : { this->m_statusProcesses, this->m_statusCpu, this->m_statusMemory })
    {
        label->setFrameShape(QFrame::NoFrame);
        label->setContentsMargins(Win7::Scaled(this, 2), 0, Win7::Scaled(this, 2), 0);
    }
    this->m_statusProcesses->setFixedWidth(Win7::Scaled(this, 103));
    this->m_statusCpu->setFixedWidth(Win7::Scaled(this, 130));
    bar->addWidget(this->m_statusProcesses);
    bar->addWidget(Win7::StatusBar::CreateSeparator(this));
    bar->addWidget(this->m_statusCpu);
    bar->addWidget(Win7::StatusBar::CreateSeparator(this));
    bar->addWidget(this->m_statusMemory, 1);
}

void MainWindow::createTrayIcon()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    this->m_tray = new QSystemTrayIcon(Win7::CpuTrayIcon(0.0), this);
    auto *menu = new QMenu(this);
    menu->addAction(tr("&Restore"), this, &MainWindow::restoreFromTray);
    menu->addAction(tr("&Close"), this, &QWidget::close);
    menu->addSeparator();
    this->m_trayAlwaysOnTop = menu->addAction(tr("&Always On Top"));
    this->m_trayAlwaysOnTop->setCheckable(true);
    connect(this->m_trayAlwaysOnTop, &QAction::toggled, this, [this](bool on)
    {
        if (this->m_alwaysOnTop->isChecked() != on)
            this->m_alwaysOnTop->setChecked(on);
    });
    this->m_tray->setContextMenu(menu);
    connect(this->m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason)
    {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            this->restoreFromTray();
    });
    this->m_tray->show();
}

void MainWindow::onMetrics()
{
    CPU *cpu = Metrics::GetCPU();
    Memory *memory = Metrics::GetMemory();
    const int cpuPercent = qBound(0, qRound(cpu->CpuPercent()), 100);
    const qint64 total = memory->MemTotalKb();
    const qint64 used = qMax<qint64>(0, total - memory->MemAvailKb());
    const int memoryPercent = total > 0 ? qRound(100.0 * double(used) / double(total)) : 0;

    this->m_statusProcesses->setText(tr("Processes: %1").arg(countProcesses()));
    this->m_statusCpu->setText(tr("CPU Usage: %1%").arg(cpuPercent));
    this->m_statusMemory->setText(tr("Physical Memory: %1%").arg(memoryPercent));
    if (this->m_tray)
    {
        this->m_tray->setIcon(Win7::CpuTrayIcon(cpuPercent / 100.0));
        this->m_tray->setToolTip(tr("CPU Usage: %1%").arg(cpuPercent));
    }
    this->m_performance->OnSample();
}

// ── Tabs and refresh ──────────────────────────────────────────────────────────

void MainWindow::updateTabActivity(int index)
{
    this->m_applications->SetActive(index == TabApplications);
    this->m_processes->SetActive(index == TabProcesses);
    this->m_services->SetActive(index == TabServices);
    this->m_performance->SetActive(index == TabPerformance);
    this->m_networking->SetActive(index == TabNetworking);
    this->m_users->SetActive(index == TabUsers);
}

void MainWindow::setUpdateSpeed(int ms, bool paused)
{
    CFG->RefreshPaused = paused;
    if (paused)
        return;
    CFG->RefreshRateMs = ms;
    Metrics::Get()->SetInterval(ms);
    this->m_processes->SetInterval(ms);
    this->m_services->SetInterval(ms);
    this->m_applications->SetInterval(ms);
    this->m_networking->SetInterval(ms);
    this->m_users->SetInterval(ms);
    if (this->m_shell)
        this->m_shell->SetInterval(ms);
}

void MainWindow::refreshNow()
{
    // Works while paused too, as F5 does on Windows
    const bool paused = CFG->RefreshPaused;
    CFG->RefreshPaused = false;
    Metrics::Get()->SetActive(false);
    Metrics::Get()->SetActive(true);
    CFG->RefreshPaused = paused;
    if (this->m_win11 && this->m_shell)
    {
        this->m_shell->RefreshNow();
        return;
    }
    switch (this->m_tabs->currentIndex())
    {
        case TabApplications: this->m_applications->RefreshNow(); break;
        case TabProcesses:    this->m_processes->RefreshNow(); break;
        case TabServices:     this->m_services->RefreshNow(); break;
        case TabNetworking:   this->m_networking->RefreshNow(); break;
        case TabUsers:        this->m_users->RefreshNow(); break;
        default: break;
    }
}

void MainWindow::goToProcess(pid_t pid)
{
    if (this->m_win11 && this->m_shell)
    {
        this->m_shell->GoToProcess(pid);
    } else
    {
        this->m_tabs->setCurrentIndex(TabProcesses);
        this->m_processes->GoToProcess(pid);
    }
    this->raise();
    this->activateWindow();
}

// ── Layouts ───────────────────────────────────────────────────────────────────

QString MainWindow::layoutTitle() const
{
    // Windows 7 calls it "Windows Task Manager", Windows 11 "Task Manager"
    return this->m_win11 ? tr("Task Manager") : tr("Windows Task Manager");
}

void MainWindow::setLayoutMode(bool win11, bool initial)
{
    if (!initial && win11 == this->m_win11)
        return;
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    // Each layout keeps its own window size
    if (!initial)
        s.setValue(QLatin1String(this->m_win11 ? SIZE_WIN11 : SIZE_WIN7), this->size());
    if (win11 && this->m_compact)
        this->setCompactMode(false);
    this->m_win11 = win11;

    if (win11 && !this->m_shell)
    {
        Win11::SettingsActions actions;
        actions.SpeedHigh = this->m_speedHigh;
        actions.SpeedNormal = this->m_speedNormal;
        actions.SpeedLow = this->m_speedLow;
        actions.SpeedPaused = this->m_speedPaused;
        actions.AlwaysOnTop = this->m_alwaysOnTop;
        actions.MinimizeOnUse = this->m_minimizeOnUse;
        actions.HideWhenMinimized = this->m_hideWhenMinimized;
        actions.SwitchLayout = this->m_switchLayout;
        actions.ThemeLight = this->m_themeLight;
        actions.ThemeDark = this->m_themeDark;
        actions.ThemeSystem = this->m_themeSystem;
        this->m_shell = new Win11::Shell(this->m_processRefreshService, actions, this->centralWidget());
        this->centralWidget()->layout()->addWidget(this->m_shell);
        connect(this->m_shell, &Win11::Shell::runNewTaskRequested, this, &MainWindow::runNewTask);
        connect(this->m_shell, &Win11::Shell::switchLayoutRequested, this, [this]() { this->setLayoutMode(false); });
        connect(this->m_shell, &Win11::Shell::servicesWindowRequested, this, &MainWindow::showServicesWindow);
        connect(this->m_shell, &Win11::Shell::resourceMonitorRequested, this, &MainWindow::showResourceMonitor);
        connect(this->m_shell, &Win11::Shell::pageChanged, this, [this]() { this->updateSamplingPolicy(); });
        connect(this->m_shell, &Win11::Shell::switchedTo, this, [this]()
        {
            if (this->m_minimizeOnUse->isChecked())
                this->showMinimized();
        });
        this->m_shell->SetInterval(CFG->RefreshRateMs);
    }

    // Windows 11 has neither menu bar nor status bar
    this->menuBar()->setVisible(!win11);
    this->statusBar()->setVisible(!win11);
    this->m_win7Central->setVisible(!win11);
    if (this->m_shell)
        this->m_shell->setVisible(win11);
    this->m_switchLayout->setText(win11 ? tr("Windows 7 &Layout") : tr("Windows 11 &Layout"));
    // The focus would stay in the hidden layout
    if (win11)
        this->m_shell->FocusPage();
    else
        this->m_tabs->setFocus(Qt::OtherFocusReason);

    // Only the pages of the layout in view refresh
    this->updateTabActivity(win11 ? -1 : this->m_tabs->currentIndex());
    if (this->m_shell)
        this->m_shell->SetActive(win11);
    this->updateSamplingPolicy();

    const QString title = this->layoutTitle();
    this->setWindowTitle(title);
    this->m_applications->SetOwnWindowCaption(title);

    if (!initial || CFG->WindowGeometry.isEmpty())
    {
        // The minimum size of the window follows the layout in view
        for (QLayout *l : { this->centralWidget()->layout(), this->layout() })
        {
            l->invalidate();
            l->activate();
        }
        QSize size = s.value(QLatin1String(win11 ? SIZE_WIN11 : SIZE_WIN7)).toSize();
        if (!size.isValid())
        {
            if (win11)
            {
                // Windows 11 opens Task Manager with a 1530 x 870 client
                // area [TM11]; a smaller screen gets most of its room
                size = Win11::Shell::DefaultSize(this);
                if (const QScreen *screen = this->screen())
                    size = size.boundedTo(screen->availableGeometry().size() * 0.9);
            } else
            {
                const QSize minimum = this->minimumSizeHint();
                const int width = qMax(Win7::Scaled(this, 396), minimum.width());
                size = QSize(width, qMax(qRound(width * 421.0 / 396.0), minimum.height()));
            }
        }
        this->resize(size.expandedTo(this->minimumSizeHint()));
    }
    s.setValue(QLatin1String(LAYOUT_KEY), QLatin1String(win11 ? LAYOUT_WIN11 : LAYOUT_WIN7));
    s.endGroup();
    if (!initial)
        QTimer::singleShot(300, this, &MainWindow::applyAlwaysOnTop);
}

void MainWindow::updateSamplingPolicy(bool monitorClosing)
{
    Metrics *metrics = Metrics::Get();
    const bool monitor = !monitorClosing && this->m_resourceMonitorWindow && this->m_resourceMonitorWindow->isVisible();
    const int page = this->m_win11 && this->m_shell ? this->m_shell->CurrentPage() : -1;
    const bool performance = monitor || page == Win11::Shell::PagePerformance;
    // The Processes and Users headers show the busiest disk
    const bool disk = performance || page == Win11::Shell::PageProcesses || page == Win11::Shell::PageUsers;
    metrics->SetSwapSamplingEnabled(performance);
    metrics->SetDiskSamplingEnabled(disk);
    metrics->SetNetworkSamplingEnabled(performance);
    metrics->SetGpuSamplingEnabled(performance);
    // A Performance view that stops pauses the metrics; the status bar,
    // the tray meter and the totals above the process list need them
    metrics->SetActive(true);
}

void MainWindow::runNewTask()
{
    RunTaskDialog dialog(this);
    dialog.setWindowTitle(tr("Create New Task"));
    dialog.exec();
}

// ── Options ───────────────────────────────────────────────────────────────────

void MainWindow::applyAlwaysOnTop()
{
    const bool on = this->m_alwaysOnTop->isChecked();
    if (Win7::KWinWindows::Available())
    {
        // Plasma (Wayland or X11): KWin keeps the window above
        Win7::KWinWindows::SetKeepAbove(QCoreApplication::applicationPid(), this->windowTitle(), on);
        return;
    }
    if (this->testAttribute(Qt::WA_WState_Created) && this->windowFlags().testFlag(Qt::WindowStaysOnTopHint) == on)
        return;
    const bool visible = this->isVisible();
    this->setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (visible)
        this->show();
}

void MainWindow::ShowFromElsewhere()
{
    this->restoreFromTray();
    // KWin keeps the focus where it is for a window that did not ask for it
    // with an activation token; a KWin script may activate it (once a window
    // hidden in the notification area is mapped again)
    QTimer::singleShot(300, this, [this]()
    {
        if (Win7::KWinWindows::Available())
            Win7::KWinWindows::ActivateWindow(QCoreApplication::applicationPid(), this->windowTitle());
    });
}

void MainWindow::restoreFromTray()
{
    this->showNormal();
    this->raise();
    this->activateWindow();
    // A window shown again is a new window for KWin
    QTimer::singleShot(400, this, &MainWindow::applyAlwaysOnTop);
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && this->isMinimized()
        && this->m_hideWhenMinimized->isChecked() && this->m_tray)
        QTimer::singleShot(0, this, &QWidget::hide);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (this->m_firstShow)
    {
        this->m_firstShow = false;
        QTimer::singleShot(400, this, &MainWindow::applyAlwaysOnTop);
    }
}

void MainWindow::setCompactMode(bool compact)
{
    this->m_compact = compact;
    this->menuBar()->setVisible(!compact);
    this->m_tabs->tabBar()->setVisible(!compact);
    this->statusBar()->setVisible(!compact);
    if (QLayout *layout = this->m_win7Central->layout())
        layout->setContentsMargins(compact ? QMargins(0, 0, 0, 0) : QMargins(6, 6, 6, 4));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonDblClick
        && (watched == this->m_tabs || watched == this->m_performance || watched == this->m_networking))
    {
        this->setCompactMode(!this->m_compact);
        return true;
    }
    if (watched == this->m_resourceMonitorWindow && event->type() == QEvent::Close)
    {
        this->m_resourceMonitor->SetActive(false);
        this->updateSamplingPolicy(true);   // the Resource Monitor stops sampling when it closes
    }
    if (watched == this->m_servicesWindow && event->type() == QEvent::Close)
    {
        if (auto *services = this->m_servicesWindow->findChild<ServicesWidget *>())
            services->SetActive(false);
    }
    return QMainWindow::eventFilter(watched, event);
}

// ── Extra windows ─────────────────────────────────────────────────────────────

void MainWindow::showResourceMonitor()
{
    if (!this->m_resourceMonitorWindow)
    {
        this->m_resourceMonitorWindow = new QWidget(nullptr, Qt::Window);
        this->m_resourceMonitorWindow->setWindowTitle(tr("Resource Monitor"));
        this->m_resourceMonitorWindow->setWindowIcon(this->windowIcon());
        auto *layout = new QVBoxLayout(this->m_resourceMonitorWindow);
        layout->setContentsMargins(0, 0, 0, 0);
        this->m_resourceMonitor = new PerformanceWidget(this->m_resourceMonitorWindow);
        layout->addWidget(this->m_resourceMonitor);
        this->m_resourceMonitorWindow->resize(960, 640);
        this->m_resourceMonitorWindow->installEventFilter(this);
    }
    Metrics *metrics = Metrics::Get();
    metrics->SetSwapSamplingEnabled(true);
    metrics->SetDiskSamplingEnabled(true);
    metrics->SetNetworkSamplingEnabled(true);
    metrics->SetGpuSamplingEnabled(true);
    this->m_resourceMonitor->SetActive(true);
    this->m_resourceMonitorWindow->show();
    this->m_resourceMonitorWindow->raise();
    this->m_resourceMonitorWindow->activateWindow();
}

void MainWindow::showServicesWindow()
{
    if (!this->m_servicesWindow)
    {
        this->m_servicesWindow = new QWidget(nullptr, Qt::Window);
        this->m_servicesWindow->setWindowTitle(tr("Services"));
        this->m_servicesWindow->setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system-services"), this->windowIcon()));
        auto *layout = new QVBoxLayout(this->m_servicesWindow);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *services = new ServicesWidget(this->m_servicesWindow, true);
        layout->addWidget(services);
        connect(services, &ServicesWidget::goToProcessRequested, this, &MainWindow::goToProcess);
        this->m_servicesWindow->resize(860, 560);
        this->m_servicesWindow->installEventFilter(this);
    }
    if (auto *services = this->m_servicesWindow->findChild<ServicesWidget *>())
        services->SetActive(true);
    this->m_servicesWindow->show();
    this->m_servicesWindow->raise();
    this->m_servicesWindow->activateWindow();
}

// ── Settings ──────────────────────────────────────────────────────────────────

void MainWindow::loadSettings()
{
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    // Windows 7 defaults: Always On Top and Minimize On Use on, Hide When Minimized off
    this->m_alwaysOnTop->setChecked(s.value(QStringLiteral("AlwaysOnTop"), true).toBool());
    this->m_minimizeOnUse->setChecked(s.value(QStringLiteral("MinimizeOnUse"), true).toBool());
    this->m_hideWhenMinimized->setChecked(s.value(QStringLiteral("HideWhenMinimized"), false).toBool());
    this->m_showFullAccountName->setChecked(s.value(QStringLiteral("ShowFullAccountName"), false).toBool());
    this->m_tabAlwaysActive->setChecked(s.value(QStringLiteral("NetworkTabAlwaysActive"), false).toBool());
    // Network Adapter History: Bytes Total only by default
    this->m_bytesSent->setChecked(s.value(QStringLiteral("NetworkBytesSent"), false).toBool());
    this->m_bytesReceived->setChecked(s.value(QStringLiteral("NetworkBytesReceived"), false).toBool());
    this->m_bytesTotal->setChecked(s.value(QStringLiteral("NetworkBytesTotal"), true).toBool());
    this->m_networking->SetHistory(this->m_bytesSent->isChecked(), this->m_bytesReceived->isChecked(), this->m_bytesTotal->isChecked());
    const bool perCpu = s.value(QStringLiteral("CpuOneGraphPerCpu"), true).toBool();
    this->m_oneGraphPerCpu->setChecked(perCpu);
    this->m_oneGraphAll->setChecked(!perCpu);
    this->m_performance->SetOneGraphPerCpu(perCpu);
    this->m_showKernelTimes->setChecked(s.value(QStringLiteral("ShowKernelTimes"), false).toBool());
    const int mode = s.value(QStringLiteral("ApplicationsView"), int(Win7::ApplicationsPage::Details)).toInt();
    this->m_applications->SetViewMode(static_cast<Win7::ApplicationsPage::ViewMode>(qBound(0, mode, 2)));
    this->m_networking->RestoreHeaderState(s.value(QStringLiteral("NetworkingHeader")).toByteArray());
    this->m_users->RestoreHeaderState(s.value(QStringLiteral("UsersHeader")).toByteArray());
    s.endGroup();
    if (this->m_trayAlwaysOnTop)
        this->m_trayAlwaysOnTop->setChecked(this->m_alwaysOnTop->isChecked());

    const int ms = CFG->RefreshRateMs;
    this->m_speedHigh->setChecked(!CFG->RefreshPaused && ms == SPEED_HIGH_MS);
    this->m_speedLow->setChecked(!CFG->RefreshPaused && ms == SPEED_LOW_MS);
    this->m_speedPaused->setChecked(CFG->RefreshPaused);
    if (!CFG->RefreshPaused && ms != SPEED_HIGH_MS && ms != SPEED_LOW_MS)
    {
        this->m_speedNormal->setChecked(true);
        this->setUpdateSpeed(SPEED_NORMAL_MS, false);
    } else
    {
        this->setUpdateSpeed(ms, CFG->RefreshPaused);
    }
}

void MainWindow::saveSettings() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    s.setValue(QStringLiteral("AlwaysOnTop"), this->m_alwaysOnTop->isChecked());
    s.setValue(QStringLiteral("MinimizeOnUse"), this->m_minimizeOnUse->isChecked());
    s.setValue(QStringLiteral("HideWhenMinimized"), this->m_hideWhenMinimized->isChecked());
    s.setValue(QStringLiteral("ShowFullAccountName"), this->m_showFullAccountName->isChecked());
    s.setValue(QStringLiteral("NetworkTabAlwaysActive"), this->m_tabAlwaysActive->isChecked());
    s.setValue(QStringLiteral("NetworkBytesSent"), this->m_bytesSent->isChecked());
    s.setValue(QStringLiteral("NetworkBytesReceived"), this->m_bytesReceived->isChecked());
    s.setValue(QStringLiteral("NetworkBytesTotal"), this->m_bytesTotal->isChecked());
    s.setValue(QStringLiteral("CpuOneGraphPerCpu"), this->m_oneGraphPerCpu->isChecked());
    s.setValue(QStringLiteral("ShowKernelTimes"), this->m_showKernelTimes->isChecked());
    s.setValue(QStringLiteral("ApplicationsView"), int(this->m_applications->GetViewMode()));
    s.setValue(QStringLiteral("NetworkingHeader"), this->m_networking->SaveHeaderState());
    s.setValue(QStringLiteral("UsersHeader"), this->m_users->SaveHeaderState());
    s.setValue(QLatin1String(this->m_win11 ? SIZE_WIN11 : SIZE_WIN7), this->size());
    s.setValue(QLatin1String(LAYOUT_KEY), QLatin1String(this->m_win11 ? LAYOUT_WIN11 : LAYOUT_WIN7));
    s.endGroup();
    if (this->m_shell)
        this->m_shell->SaveSettings();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    this->saveSettings();
    CFG->WindowGeometry = this->saveGeometry();
    CFG->WindowState    = this->saveState();
    CFG->Save();
    if (this->m_resourceMonitorWindow)
        this->m_resourceMonitorWindow->close();
    if (this->m_servicesWindow)
        this->m_servicesWindow->close();
    if (this->m_tray)
        this->m_tray->hide();
    QMainWindow::closeEvent(event);
    QApplication::quit();
}

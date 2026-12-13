// SPDX-License-Identifier: GPL-3.0-or-later
// Integration checks for a disposable Debian guest. Only act on fixtures that
// the runner creates in this boot. There is deliberately no target argument.
#include "os/servicehelper.h"
#include "win7/applicationspage.h"
#include "win7/desktopwindows.h"
#include "win7/processactions.h"
#include "win7/performancepage.h"
#include "win7/networkingpage.h"
#include "metrics.h"
#include "system/kernel.h"
#include <QLabel>
#include "win7/userspage.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFile>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace Win7;

namespace
{
    void check(bool condition, const char *label)
    {
        fprintf(stderr, "%s %s\n", condition ? "PASS" : "FAIL", label);
        if (!condition)
            std::exit(1);
    }

    QByteArray run(const QString &command, const QStringList &args)
    {
        QProcess process;
        process.start(command, args);
        if (!process.waitForFinished(5000))
            return {};
        return process.readAllStandardOutput().trimmed();
    }

    void confirm(bool accept = true)
    {
        QTimer::singleShot(120, qApp, [accept]()
        {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            check(box != nullptr, "confirmation shown");
            for (auto *button : box->buttons())
                if (box->buttonRole(button) == (accept ? QMessageBox::AcceptRole : QMessageBox::RejectRole)
                    || (accept && box->buttonRole(button) == QMessageBox::YesRole))
                {
                    button->click();
                    return;
                }
            check(false, "expected dialog action");
        });
    }

    void processes()
    {
        QProcess child;
        child.start("sleep", {"90"});
        check(child.waitForStarted(), "fixture started");
        const pid_t pid = child.processId();
        confirm(false);
        check(!ProcessActions::EndProcess(nullptr, pid, "sleep") && !child.waitForFinished(100), "cancel preserves process");
        confirm();
        QTimer::singleShot(250, qApp, []() { QApplication::activeModalWidget()->close(); });
        check(!ProcessActions::EndProcess(nullptr, pid, "sleep", 1) && !child.waitForFinished(100), "stale selection refused");

        ProcessActions::SetPriority(nullptr, pid, OS::Process::Win7BelowNormal);
        check(getpriority(PRIO_PROCESS, pid) == 5, "renice");
        QTimer::singleShot(150, qApp, []()
        {
            auto *dialog = QApplication::activeModalWidget();
            auto *list = dialog->findChild<QListWidget *>();
            check(list && list->count() > 2, "affinity dialog");
            list->item(0)->setCheckState(Qt::Unchecked);
            list->item(1)->setCheckState(Qt::Checked);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        ProcessActions::SetAffinity(nullptr, pid, "sleep");
        cpu_set_t mask;
        check(sched_getaffinity(pid, sizeof(mask), &mask) == 0 && CPU_COUNT(&mask) == 1 && CPU_ISSET(0, &mask), "affinity");

        quint64 started = 0;
        for (const auto &proc : OS::Process::LoadAll())
            if (proc.PID == pid)
                started = proc.StartTimeTicks;
        check(started != 0, "read start time");
        auto tracer = [pid]()
        {
            QFile status(QString("/proc/%1/status").arg(pid));
            if (status.open(QIODevice::ReadOnly))
                for (const auto &line : status.readAll().split('\n'))
                    if (line.startsWith("TracerPid:"))
                        return line.mid(10).trimmed().toInt();
            return -1;
        };
        confirm();
        ProcessActions::Debug(nullptr, pid, started);
        check(QTest::qWaitFor([&]() { return tracer() > 0; }), "debugger attached");
        QTest::qWait(750);
        run("xdotool", {"search", "--onlyvisible", "--class", "XTerm", "windowfocus"});
        run("xdotool", {"type", "detach"});
        run("xdotool", {"key", "Return"});
        check(QTest::qWaitFor([&]() { return tracer() == 0; }), "debugger detached");
        run("xdotool", {"type", "quit"});
        run("xdotool", {"key", "Return"});

        bool dumped = false;
        bool finished = false;
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, [&]()
        {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            QFile file(box->text().section('\n', -1));
            dumped = file.open(QIODevice::ReadOnly) && file.read(4) == "\x7f" "ELF";
            if (!dumped)
                fprintf(stderr, "%s\n", qPrintable(box->text()));
            finished = true;
            box->accept();
        });
        confirm();
        ProcessActions::CreateDump(nullptr, pid);
        poll.start(100);
        check(QTest::qWaitFor([&]() { return finished; }, 15000) && dumped && !child.waitForFinished(100),
              "ELF core created and process resumed");
        poll.stop();

        confirm();
        check(ProcessActions::EndProcess(nullptr, pid, "sleep") && child.waitForFinished(2000), "end process");

        QProcess tree;
        tree.start("/bin/sh", {"-c", "trap '' TERM; sleep 100 & echo $!; wait"});
        check(tree.waitForReadyRead(), "tree fixture started");
        const int descendant = tree.readLine().trimmed().toInt();
        check(descendant > 1, "descendant PID");
        confirm();
        check(ProcessActions::EndProcessTree(nullptr, tree.processId(), "sh"), "end tree confirmed");
        QTest::qWait(500);
        check(tree.state() == QProcess::Running, "SIGTERM grace period");
        check(QTest::qWaitFor([&]() { return tree.state() == QProcess::NotRunning; }, 4500)
              && !QFile::exists(QString("/proc/%1").arg(descendant)), "SIGKILL reaches parent and child");
    }

    void services()
    {
        using Helper = OS::ServiceHelper;
        const QString unit = "taskmgr-fixture.service";
        auto mainPid = [&]() { return run("systemctl", {"show", "-p", "MainPID", "--value", unit}).toInt(); };
        check(Helper::ManageUnit(unit, Helper::UnitAction::Start)
              && QTest::qWaitFor([&]() { return mainPid() > 1; }), "start service");
        const int pid = mainPid();
        check(Helper::ManageUnit(unit, Helper::UnitAction::Restart)
              && QTest::qWaitFor([&]() { const int current = mainPid(); return current > 1 && current != pid; }), "restart service");
        check(Helper::ManageUnit(unit, Helper::UnitAction::Stop)
              && QTest::qWaitFor([&]() { return mainPid() == 0; }), "stop service");
    }

    void sessions()
    {
        const auto id = qEnvironmentVariable("TEST_SESSION");
        check(!id.isEmpty(), "disposable logind session created");
        UsersPage page;
        page.RefreshNow();
        auto *list = page.List();
        for (int i = 0; i < list->topLevelItemCount(); ++i)
        {
            auto *row = list->topLevelItem(i);
            if (row->text(1) == id && row->text(0) == "tester")
                row->setSelected(true);
        }
        check(list->selectedItems().size() == 1, "only the disposable session selected");
        for (auto *button : page.findChildren<QPushButton *>())
        {
            if (button->text() == "&Disconnect")
            {
                button->click();
                QTest::qWait(400);
            }
        }
        for (auto *button : page.findChildren<QPushButton *>())
        {
            if (button->text() == "&Logoff")
            {
                confirm();
                button->click();
                break;
            }
        }
        check(QTest::qWaitFor([&]() { return !QFile::exists("/run/systemd/sessions/" + id); }, 8000), "log off test session");
    }

    void windows()
    {
        PerformancePage stats;
        stats.SetActive(true);
        check(Metrics::GetKernel()->ProcessCount() > 0 && Metrics::GetKernel()->ThreadCount() > 0,
              "first performance sample");
        stats.SetActive(false);
        NetworkingPage networking;
        auto *empty = networking.findChild<QLabel *>();
        check(empty && !empty->isHidden() && empty->text() == "No Active Network Adapters Found.", "offline networking page");
        QProcess probe;
        probe.start(QCoreApplication::applicationFilePath(), {"--window"});
        check(probe.waitForStarted(), "ping fixture launched");
        ApplicationsPage page;
        page.show();
        auto *view = page.findChild<QTreeWidget *>();
        auto status = [&](const QString &expected)
        {
            page.RefreshNow();
            return view->topLevelItemCount() == 1 && view->topLevelItem(0)->text(0) == "Ping fixture"
                   && view->topLevelItem(0)->text(1) == expected;
        };
        check(QTest::qWaitFor([&]() { return status("Running"); }), "responsive window");
        const auto target = static_cast<pid_t>(probe.processId());
        check(target > 1 && ::kill(target, SIGSTOP) == 0, "pause fixture");
        QTest::qWait(400);
        page.RefreshNow();
        QTest::qWait(5500);
        check(status("Not Responding"), "detect unresponsive window");
        check(::kill(target, SIGCONT) == 0 && QTest::qWaitFor([&]() { return status("Running"); }), "window recovered");
        probe.terminate();
        check(probe.waitForFinished(3000), "ping fixture finished");

        QProcess first, second;
        first.start("xterm", {"-title", "Fixture Alpha", "-e", "sleep", "90"});
        second.start("xterm", {"-title", "Fixture Beta", "-e", "sleep", "90"});
        check(first.waitForStarted() && second.waitForStarted(), "test windows launched");
        check(QTest::qWaitFor([&]() { page.RefreshNow(); return view->topLevelItemCount() == 2; }), "Applications lists two windows");
        auto *row = view->topLevelItem(0);
        const QString id = row->data(0, Qt::UserRole).toString();
        check(row->text(0) == "Fixture Alpha" && DesktopWindows::ProcessId(id) == first.processId(), "title and PID");
        const QString xid = id.section(':', 1, 1);
        auto state = [&]() { return run("xprop", {"-id", xid, "_NET_WM_STATE"}); };
        auto geometry = [&]() { return run("xdotool", {"getwindowgeometry", "--shell", xid}); };
        row->setSelected(true);
        page.Minimize();
        check(QTest::qWaitFor([&]() { return state().contains("_HIDDEN"); }), "minimize");
        page.BringToFront();
        check(QTest::qWaitFor([&]() { return run("xdotool", {"getactivewindow"}) == xid.toLatin1(); }), "activate");
        page.Maximize();
        check(QTest::qWaitFor([&]() { return state().contains("MAXIMIZED_VERT"); }), "maximize");
        view->selectAll();
        view->sortByColumn(0, Qt::DescendingOrder);
        page.RefreshNow();
        check(page.SelectedCount() == 2, "multiple selection survives reordering");
        page.SetViewMode(ApplicationsPage::LargeIcons);
        check(page.SelectedCount() == 2, "large icons selection");
        page.SetViewMode(ApplicationsPage::SmallIcons);
        page.SetViewMode(ApplicationsPage::Details);
        check(page.SelectedCount() == 2, "details selection");
        page.TileVertically();
        QTest::qWait(750);
        const auto vertical = geometry();
        page.TileHorizontally();
        QTest::qWait(750);
        const auto horizontal = geometry();
        page.Cascade();
        QTest::qWait(750);
        const auto cascade = geometry();
        fprintf(stderr, "Geometries %s / %s / %s\n", vertical.constData(), horizontal.constData(), cascade.constData());
        check(!vertical.isEmpty() && horizontal != vertical && horizontal != cascade && vertical != cascade, "tile both ways and cascade");
        for (auto *button : page.findChildren<QPushButton *>())
            if (button->text() == "&End Task")
                button->click();
        check(first.waitForFinished(3000) && second.waitForFinished(3000), "close both windows");
    }
}

int main(int argc, char **argv)
{
    if (!QFile::exists("/run/taskmgr-disposable") || run("systemd-detect-virt", {}) != "kvm")
        return 77;
    QApplication app(argc, argv);
    QTimer::singleShot(55000, &app, []() { check(false, "guest timeout"); });
    if (app.arguments().contains("--window"))
    {
        QWidget fixture;
        fixture.setWindowTitle("Ping fixture");
        fixture.show();
        return app.exec();
    }
    if (getuid() == 0)
    {
        processes();
        services();
        sessions();
    } else
    {
        windows();
    }
    return 0;
}

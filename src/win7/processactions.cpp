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

#include "processactions.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <memory>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

using namespace Win7;

namespace
{
    //! Fields of /proc/<pid>/stat after the command name: [0] = state,
    //! [1] = ppid, ... [19] = start time.
    QList<QByteArray> statFields(pid_t pid)
    {
        QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        const QByteArray line = file.readAll();
        const int close = line.lastIndexOf(')');
        if (close < 0)
            return {};
        return line.mid(close + 2).split(' ');
    }

    quint64 startTime(pid_t pid)
    {
        const QList<QByteArray> f = statFields(pid);
        return f.size() > 19 ? f.at(19).toULongLong() : 0;
    }

    bool validTarget(QWidget *parent, pid_t pid, quint64 started)
    {
        if (pid > 1 && pid != ::getpid() && started && startTime(pid) == started)
            return true;
        QMessageBox::warning(parent, ProcessActions::tr("Windows Task Manager"),
                             ProcessActions::tr("The selected process is protected or is no longer running."));
        return false;
    }

    QList<pid_t> threadsOf(pid_t pid)
    {
        QList<pid_t> tids;
        const QStringList entries = QDir(QStringLiteral("/proc/%1/task").arg(pid)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &e : entries)
        {
            bool ok = false;
            const int tid = e.toInt(&ok);
            if (ok)
                tids << tid;
        }
        if (tids.isEmpty())
            tids << pid;
        return tids;
    }

    //! The process and everything below it, children first.
    QList<OS::Process::Identity> treeOf(pid_t root, quint64 started)
    {
        QHash<pid_t, QList<OS::Process::Identity>> children;
        const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &e : entries)
        {
            bool ok = false;
            const int pid = e.toInt(&ok);
            if (!ok)
                continue;
            const QList<QByteArray> f = statFields(pid);
            if (f.size() > 19)
                children[f.at(1).toInt()].append({pid, f.at(19).toULongLong()});
        }
        QList<OS::Process::Identity> order { {root, started} };
        for (int i = 0; i < order.size(); ++i)
            order.append(children.take(order.at(i).PID));
        std::reverse(order.begin(), order.end());
        return order;
    }

    // Resolve the complete selection before sending signals. Holding pidfds
    // through the grace period makes delayed escalation safe across PID reuse.
    bool terminate(const QList<OS::Process::Identity> &targets)
    {
        QList<QDBusUnixFileDescriptor> handles;
        for (const auto &target : targets)
        {
            if (target.PID <= 1 || target.PID == ::getpid())
                return false;
            const int fd = ::syscall(SYS_pidfd_open, target.PID, 0);
            if (fd < 0)
            {
                if (errno == ESRCH)
                    continue;
                return false;
            }
            QDBusUnixFileDescriptor handle;
            handle.giveFileDescriptor(fd);
            if (!target.StartTimeTicks || startTime(target.PID) != target.StartTimeTicks)
                return false;
            if (::syscall(SYS_pidfd_send_signal, fd, 0, nullptr, 0) != 0 && errno != ESRCH)
                return false;
            handles.append(handle);
        }
        bool ok = true;
        QList<QDBusUnixFileDescriptor> sent;
        for (const auto &handle : handles)
        {
            if (::syscall(SYS_pidfd_send_signal, handle.fileDescriptor(), SIGTERM, nullptr, 0) == 0)
                sent.append(handle);
            else if (errno != ESRCH)
                ok = false;
        }
        if (!sent.isEmpty())
        {
            QTimer::singleShot(3000, qApp, [sent]()
            {
                for (const auto &handle : sent)
                    ::syscall(SYS_pidfd_send_signal, handle.fileDescriptor(), SIGKILL, nullptr, 0);
            });
        }
        return ok;
    }

    bool confirm(QWidget *parent, const QString &instruction, const QString &content, const QString &action)
    {
        QMessageBox box(parent);
        box.setWindowTitle(ProcessActions::tr("Windows Task Manager"));
        box.setIcon(QMessageBox::NoIcon);
        box.setTextFormat(Qt::PlainText);
        box.setText(instruction);
        box.setInformativeText(content);
        QPushButton *accept = box.addButton(action, QMessageBox::AcceptRole);
        QPushButton *cancel = box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(cancel);
        box.exec();
        return box.clickedButton() == accept;
    }
}

bool ProcessActions::EndTask(QWidget *parent, const QList<pid_t> &pids)
{
    QList<OS::Process::Identity> targets;
    for (pid_t pid : pids)
        targets.append({pid, startTime(pid)});
    if (terminate(targets))
        return true;
    accessDenied(parent, tr("Unable to Terminate Process"));
    return false;
}

void ProcessActions::accessDenied(QWidget *parent, const QString &title)
{
    QMessageBox::warning(parent, title, tr("The operation could not be completed.") + QStringLiteral("\n\n") + tr("Access is denied."));
}

bool ProcessActions::EndProcess(QWidget *parent, pid_t pid, const QString &name, quint64 started)
{
    if (!started)
        started = startTime(pid);
    if (!confirm(parent, tr("Do you want to end %1?").arg(name),
                 tr("If an open program is associated with this process, it will close and you will lose any unsaved data. "
                    "If you end a system process, it might result in system instability. Are you sure you want to continue?"),
                 tr("End process")))
        return false;
    if (!validTarget(parent, pid, started))
        return false;
    if (!terminate({ {pid, started} }))
    {
        accessDenied(parent, tr("Unable to Terminate Process"));
        return false;
    }
    return true;
}

bool ProcessActions::EndProcessTree(QWidget *parent, pid_t pid, const QString &name, quint64 started)
{
    if (!started)
        started = startTime(pid);
    if (!confirm(parent, tr("Do you want to end the process tree of %1?").arg(name),
                 tr("If open programs or processes are associated with this process tree, they will close and you will lose any "
                    "unsaved data. If you end a system process, it might result in system instability. Are you sure you want to continue?"),
                 tr("End process tree")))
        return false;
    if (!validTarget(parent, pid, started))
        return false;
    if (!terminate(treeOf(pid, started)))
    {
        accessDenied(parent, tr("Unable to Terminate Process"));
        return false;
    }
    return true;
}

void ProcessActions::SetPriority(QWidget *parent, pid_t pid, OS::Process::Win7Priority priority, quint64 started)
{
    if (!validTarget(parent, pid, started ? started : startTime(pid)))
        return;
    // Nice values belong to threads on Linux, so set every thread
    const int nice = OS::Process::Win7NiceFor(priority);
    bool denied = false;
    for (pid_t tid : threadsOf(pid))
    {
        if (::setpriority(PRIO_PROCESS, static_cast<id_t>(tid), nice) != 0 && errno != ESRCH)
            denied = true;
    }
    if (denied)
        accessDenied(parent, tr("Unable to Change Priority"));
}

void ProcessActions::SetAffinity(QWidget *parent, pid_t pid, const QString &name, quint64 started)
{
    if (!started)
        started = startTime(pid);
    const int cpus = qMax(1, static_cast<int>(::sysconf(_SC_NPROCESSORS_CONF)));
    if (cpus > CPU_SETSIZE)
    {
        QMessageBox::warning(parent, tr("Processor Affinity"), tr("This system exceeds the supported CPU count."));
        return;
    }
    if (!validTarget(parent, pid, started))
        return;
    cpu_set_t current;
    CPU_ZERO(&current);
    if (::sched_getaffinity(pid, sizeof(current), &current) != 0)
    {
        accessDenied(parent, tr("Unable to Access or Set Process Affinity"));
        return;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Processor Affinity"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(11, 11, 11, 11);
    auto *label = new QLabel(tr("Which processors are allowed to run %1?").arg(QStringLiteral("“%1”").arg(name)), &dialog);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *list = new QListWidget(&dialog);
    auto *all = new QListWidgetItem(tr("<All Processors>"), list);
    all->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
    bool everyCpu = true;
    for (int i = 0; i < cpus; ++i)
    {
        auto *item = new QListWidgetItem(tr("CPU %1").arg(i), list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool set = CPU_ISSET(i, &current);
        item->setCheckState(set ? Qt::Checked : Qt::Unchecked);
        everyCpu = everyCpu && set;
    }
    all->setCheckState(everyCpu ? Qt::Checked : Qt::Unchecked);
    bool updating = false;
    QObject::connect(list, &QListWidget::itemChanged, &dialog, [list, all, &updating](QListWidgetItem *changed)
    {
        if (updating)
            return;
        updating = true;
        if (changed == all)
        {
            for (int i = 1; i < list->count(); ++i)
                list->item(i)->setCheckState(all->checkState());
        } else
        {
            bool every = true;
            for (int i = 1; i < list->count(); ++i)
                every = every && list->item(i)->checkState() == Qt::Checked;
            all->setCheckState(every ? Qt::Checked : Qt::Unchecked);
        }
        updating = false;
    });
    layout->addWidget(list, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, list]()
    {
        bool any = false;
        for (int i = 1; i < list->count(); ++i)
            any = any || list->item(i)->checkState() == Qt::Checked;
        if (!any)
        {
            QMessageBox::warning(&dialog, tr("Invalid Option"), tr("The process must have affinity with at least one processor"));
            return;
        }
        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(280, 320);
    if (dialog.exec() != QDialog::Accepted || !validTarget(parent, pid, started))
        return;

    cpu_set_t wanted;
    CPU_ZERO(&wanted);
    for (int i = 1; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked)
            CPU_SET(i - 1, &wanted);
    bool denied = false;
    for (pid_t tid : threadsOf(pid))
        if (::sched_setaffinity(tid, sizeof(wanted), &wanted) != 0 && errno != ESRCH)
            denied = true;
    if (denied)
        QMessageBox::warning(parent, tr("Processor Affinity"),
                             tr("Unable to set affinity. Check permissions and the CPUs allowed by the system."));
}

void ProcessActions::Debug(QWidget *parent, pid_t pid, quint64 started)
{
    if (!confirm(parent, tr("Debug process %1?").arg(pid),
                 tr("Attaching the debugger pauses the process. Use detach to resume it."), tr("Debug"))
        || !validTarget(parent, pid, started))
        return;
    if (!QFileInfo(QStringLiteral("/usr/bin/gdb")).isExecutable()
        || !QProcess::startDetached(QStringLiteral("/usr/bin/x-terminal-emulator"),
                                    { "-e", "/usr/bin/gdb", "-nx", "-iex", "set auto-load off",
                                      "-iex", "set debuginfod enabled off", "-p", QString::number(pid) }))
        QMessageBox::warning(parent, tr("Debug"), tr("Install GDB and a terminal emulator to debug a process."));
}

void ProcessActions::CreateDump(QWidget *parent, pid_t pid, quint64 started)
{
    if (!started)
        started = startTime(pid);
    if (!confirm(parent, tr("Create a dump file for process %1?").arg(pid),
                 tr("This pauses the process briefly. The file may contain private data and can be very large."),
                 tr("Create Dump File")) || !validTarget(parent, pid, started))
        return;

    auto dir = std::make_shared<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/taskmgr-XXXXXX"));
    if (!dir->isValid() || !QFileInfo(QStringLiteral("/usr/bin/gdb")).isExecutable())
    {
        QMessageBox::warning(parent, tr("Create Dump File"), tr("Check the temporary directory and install GDB."));
        return;
    }
    auto *debugger = new QProcess(parent);
    debugger->setStandardOutputFile(QProcess::nullDevice());
    debugger->setStandardErrorFile(QProcess::nullDevice());
    debugger->setWorkingDirectory(dir->path());
    QObject::connect(debugger, &QProcess::errorOccurred, debugger, [parent, debugger](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            debugger->deleteLater();
            QMessageBox::warning(parent, tr("Create Dump File"), tr("Unable to start GDB."));
        }
    });
    QObject::connect(debugger, &QProcess::finished, debugger, [parent, dir, debugger](int code, QProcess::ExitStatus status)
    {
        debugger->deleteLater();
        const QString file = dir->filePath(QStringLiteral("core"));
        if (status != QProcess::NormalExit || code != 0 || QFileInfo(file).size() <= 0)
        {
            QMessageBox::warning(parent, tr("Create Dump File"),
                                 tr("Dump failed. Check available space and permission to trace the process."));
            return;
        }
        dir->setAutoRemove(false);
        QMessageBox::information(parent, tr("Create Dump File"), tr("The file has been created in:\n%1").arg(file));
    });
    debugger->start(QStringLiteral("/usr/bin/gdb"), { "-nx", "-batch", "-iex", "set auto-load off",
                    "-iex", "set debuginfod enabled off", "-p", QString::number(pid),
                    "-ex", "generate-core-file core", "-ex", "detach" });
}

void ProcessActions::OpenFileLocation(pid_t pid)
{
    ShowFile(QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget());
}

void ProcessActions::ShowFile(const QString &exe)
{
    if (exe.isEmpty())
        return;
    // Ask the file manager to select the file; fall back to opening the folder
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.FileManager1")).value())
    {
        QDBusMessage show = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"),
                                                           QStringLiteral("/org/freedesktop/FileManager1"),
                                                           QStringLiteral("org.freedesktop.FileManager1"),
                                                           QStringLiteral("ShowItems"));
        show << QStringList { QUrl::fromLocalFile(exe).toString() } << QString();
        bus.send(show);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(exe).absolutePath()));
}

void ProcessActions::Properties(pid_t pid)
{
    ShowFileProperties(QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget());
}

void ProcessActions::ShowFileProperties(const QString &exe)
{
    if (exe.isEmpty())
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface() || !bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.FileManager1")).value())
        return;
    QDBusMessage show = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"),
                                                       QStringLiteral("/org/freedesktop/FileManager1"),
                                                       QStringLiteral("org.freedesktop.FileManager1"),
                                                       QStringLiteral("ShowItemProperties"));
    show << QStringList { QUrl::fromLocalFile(exe).toString() } << QString();
    bus.send(show);
}

QString ProcessActions::ServiceOf(pid_t pid)
{
    QFile file(QStringLiteral("/proc/%1/cgroup").arg(pid));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (const QByteArray &line : lines)
    {
        // "0::/system.slice/sshd.service" (v2) or "1:name=systemd:/system.slice/..." (v1)
        const int pathStart = line.indexOf(":/");
        if (pathStart < 0)
            continue;
        const QByteArray path = line.mid(pathStart + 1);
        if (!path.startsWith("/system.slice/"))
            continue;
        const QList<QByteArray> parts = path.split('/');
        for (int i = parts.size() - 1; i >= 0; --i)
            if (parts.at(i).endsWith(".service"))
                return QString::fromUtf8(parts.at(i).left(parts.at(i).size() - 8));
    }
    return {};
}

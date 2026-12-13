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

#ifndef WIN7_PROCESSACTIONS_H
#define WIN7_PROCESSACTIONS_H

#include "../os/process.h"

#include <QCoreApplication>
#include <QString>
#include <sys/types.h>

class QWidget;

namespace Win7
{
    //! The process commands of the Windows 7 Processes tab, with the
    //! Windows 7 confirmation and error texts.
    class ProcessActions
    {
        Q_DECLARE_TR_FUNCTIONS(ProcessActions)

        public:
            //! "Do you want to end <name>?" then SIGTERM, and SIGKILL if the
            //! process is still there three seconds later.
            static bool EndProcess(QWidget *parent, pid_t pid, const QString &name, quint64 started = 0);
            //! The same for the process and all of its descendants.
            static bool EndProcessTree(QWidget *parent, pid_t pid, const QString &name, quint64 started = 0);
            //! End task of the Windows 11 layout: the same signals for every
            //! process, without asking first, as Windows 11 ends an app.
            static bool EndTask(QWidget *parent, const QList<pid_t> &pids);
            //! Set Priority: renices every thread of the process.
            static void SetPriority(QWidget *parent, pid_t pid, OS::Process::Win7Priority priority, quint64 started = 0);
            //! Set Affinity...: the Processor Affinity dialog.
            static void SetAffinity(QWidget *parent, pid_t pid, const QString &name, quint64 started = 0);
            //! Attach the distribution debugger, subject to normal ptrace permissions.
            static void Debug(QWidget *parent, pid_t pid, quint64 started);
            static void CreateDump(QWidget *parent, pid_t pid, quint64 started = 0);
            //! Open File Location: shows the executable in the file manager.
            static void OpenFileLocation(pid_t pid);
            //! Properties: the file manager's properties dialog for the executable.
            static void Properties(pid_t pid);
            //! Shows a file selected in the file manager (or opens its folder).
            static void ShowFile(const QString &path);
            //! The file manager's properties dialog for a file.
            static void ShowFileProperties(const QString &path);
            //! The systemd service (without .service) whose cgroup holds the process.
            static QString ServiceOf(pid_t pid);

        private:
            static void accessDenied(QWidget *parent, const QString &title);
    };
}

#endif // WIN7_PROCESSACTIONS_H

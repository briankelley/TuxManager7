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

#ifndef WIN7_APPLICATIONSPAGE_H
#define WIN7_APPLICATIONSPAGE_H

#include <QStringList>
#include <QWidget>
#include <sys/types.h>

class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTimer;
class QTreeWidget;

namespace Win7
{
    //! The Windows 7 Applications tab: the open windows (Task, Status) with
    //! End Task, Switch To and New Task...
    class ApplicationsPage : public QWidget
    {
        Q_OBJECT

        public:
            enum ViewMode { LargeIcons, SmallIcons, Details };

            explicit ApplicationsPage(QWidget *parent = nullptr);
            void SetActive(bool active);
            void SetInterval(int ms);
            void SetViewMode(ViewMode mode);
            ViewMode GetViewMode() const { return this->m_viewMode; }
            int SelectedCount() const { return this->selectedUuids().size(); }
            //! Windows 7 does not list Task Manager itself: windows with
            //! this title are left out.
            void SetOwnWindowCaption(const QString &caption) { this->m_ownCaption = caption; }

        public slots:
            void RefreshNow();
            // Windows menu
            void TileHorizontally();
            void TileVertically();
            void Minimize();
            void Maximize();
            void Cascade();
            void BringToFront();

        signals:
            void newTaskRequested();
            //! A window was activated through Switch To (for Options > Minimize On Use).
            void switchedTo();
            void selectionChanged();
            void viewModeChanged(Win7::ApplicationsPage::ViewMode mode);
            void goToProcessRequested(pid_t pid);

        private:
            QStringList selectedUuids() const;
            QString selectedUuid() const;
            void endTask();
            void switchTo();
            void queryProcess(bool dump);
            void handleProcess(pid_t pid);
            void contextMenu(const QPoint &pos);
            void updateButtons();

            QStackedWidget *m_stack;
            QTreeWidget    *m_details;
            QListWidget    *m_icons;
            QLabel         *m_unavailable;
            QPushButton    *m_endTask;
            QPushButton    *m_switchTo;
            QPushButton    *m_newTask;
            QTimer         *m_timer;
            QString         m_pendingProcessQuery;
            QString         m_ownCaption;
            ViewMode        m_viewMode { Details };
            bool            m_active { false };
            bool            m_dumpRequested { false };
    };
}

#endif // WIN7_APPLICATIONSPAGE_H

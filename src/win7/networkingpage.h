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

#ifndef WIN7_NETWORKINGPAGE_H
#define WIN7_NETWORKINGPAGE_H

#include "../historybuffer.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QWidget>

#include <memory>
#include <vector>

class QLabel;
class QGridLayout;
class QGroupBox;
class QTimer;
class QTreeWidget;
class QHeaderView;

namespace Win7
{
    class HistoryGraph;

    //! The Windows 7 Networking tab: one utilization graph per network
    //! adapter (percent of its link speed, auto scaled) and the adapter list.
    class NetworkingPage : public QWidget
    {
        Q_OBJECT

        public:
            enum Column
            {
                ColName = 0,
                ColUtilization,
                ColLinkSpeed,
                ColState,
                ColDescription,
                ColSentThroughput,
                ColReceivedThroughput,
                ColThroughput,
                ColSent,
                ColReceived,
                ColBytes,
                ColSentInterval,
                ColReceivedInterval,
                ColBytesInterval,
                ColCount
            };

            explicit NetworkingPage(QWidget *parent = nullptr);
            ~NetworkingPage() override;
            void SetActive(bool active);
            void SetInterval(int ms);
            //! Options > Tab Always Active: keep sampling while hidden.
            void SetAlwaysActive(bool always);
            bool AlwaysActive() const { return this->m_alwaysActive; }
            //! View > Network Adapter History
            void SetHistory(bool sent, bool received, bool total);
            bool ShowSent() const { return this->m_showSent; }
            bool ShowReceived() const { return this->m_showReceived; }
            bool ShowTotal() const { return this->m_showTotal; }
            QHeaderView *Header() const;
            QByteArray SaveHeaderState() const;
            void RestoreHeaderState(const QByteArray &state);

        public slots:
            void RefreshNow();

        private:
            struct Adapter;

            void discover();
            void sample();
            void refreshLinkSpeeds();
            void rebuildGraphs();
            void updateGraphSeries();
            void updateTable();
            void updateTimer();

            std::vector<std::unique_ptr<Adapter>> m_adapters;
            QLabel       *m_empty;
            QWidget      *m_graphsHost;
            QGridLayout  *m_graphsLayout;
            QTreeWidget  *m_table;
            QPointer<QObject> m_columnFitter;
            QTimer       *m_timer;
            QElapsedTimer m_clock;
            qint64        m_lastSampleMs { -1 };
            int           m_samplesSinceSpeedCheck { 0 };
            bool          m_active { false };
            bool          m_alwaysActive { false };
            bool          m_showSent { false };
            bool          m_showReceived { false };
            bool          m_showTotal { true };
    };
}

#endif // WIN7_NETWORKINGPAGE_H

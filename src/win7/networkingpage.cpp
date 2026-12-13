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

#include "networkingpage.h"
#include "win7views.h"
#include "win7widgets.h"
#include "../configuration.h"
#include "../globals.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace Win7;

struct NetworkingPage::Adapter
{
    QString Interface;          ///< e.g. enp3s0
    QString Name;               ///< e.g. Local Area Connection
    QString Description;        ///< e.g. enp3s0 (r8169)
    bool    Wireless { false };
    bool    Connected { false };
    int     LinkMbps { 0 };     ///< 0 = unknown
    bool    HavePrevious { false };
    quint64 PrevRx { 0 }, PrevTx { 0 };
    quint64 StartRx { 0 }, StartTx { 0 };
    quint64 IntervalRx { 0 }, IntervalTx { 0 };
    double  RxPercent { 0.0 }, TxPercent { 0.0 };
    HistoryBuffer Total { TUX_MANAGER_HISTORY_SIZE };
    HistoryBuffer Sent { TUX_MANAGER_HISTORY_SIZE };
    HistoryBuffer Received { TUX_MANAGER_HISTORY_SIZE };
    QGroupBox    *Box { nullptr };
    HistoryGraph *Graph { nullptr };
    QTreeWidgetItem *Item { nullptr };
};

namespace
{
    QByteArray readSysFile(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll().trimmed();
    }

    //! "1 %", "0.50 %", "12.50 %"
    QString scaleText(double value)
    {
        if (std::fabs(value - std::round(value)) < 1e-9)
            return QStringLiteral("%1 %").arg(qRound(value));
        return QStringLiteral("%1 %").arg(value, 0, 'f', 2);
    }

    QString percentText(double value)
    {
        if (value < 0.005)
            return QStringLiteral("0 %");
        if (value < 1.0)
            return QStringLiteral("%1 %").arg(value, 0, 'f', 2);
        return QStringLiteral("%1 %").arg(qRound(value));
    }

    QString linkSpeedText(int mbps)
    {
        if (mbps <= 0)
            return QString();
        if (mbps >= 1000)
        {
            const double gbps = mbps / 1000.0;
            if (std::fabs(gbps - std::round(gbps)) < 1e-9)
                return QStringLiteral("%1 Gbps").arg(qRound(gbps));
            return QStringLiteral("%1 Gbps").arg(gbps, 0, 'f', 1);
        }
        return QStringLiteral("%1 Mbps").arg(mbps);
    }

    //! Windows rescales the graph in steps; it rests at 1 % when idle.
    double scaleFor(double maximum)
    {
        static const double steps[] = { 1.0, 5.0, 10.0, 25.0, 50.0, 100.0 };
        for (double s : steps)
            if (maximum <= s)
                return s;
        return 100.0;
    }

    //! Link speed of a Wi-Fi card from NetworkManager (kbit/s → Mbit/s).
    int networkManagerBitrateMbps(const QString &interfaceName)
    {
        QDBusConnection bus = QDBusConnection::systemBus();
        if (!bus.interface() || !bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.NetworkManager")).value())
            return 0;
        QDBusMessage find = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.NetworkManager"),
                                                           QStringLiteral("/org/freedesktop/NetworkManager"),
                                                           QStringLiteral("org.freedesktop.NetworkManager"),
                                                           QStringLiteral("GetDeviceByIpIface"));
        find << interfaceName;
        const QDBusMessage found = bus.call(find, QDBus::Block, 500);
        if (found.type() != QDBusMessage::ReplyMessage || found.arguments().isEmpty())
            return 0;
        const QString path = found.arguments().constFirst().value<QDBusObjectPath>().path();
        if (path.isEmpty())
            return 0;
        QDBusMessage get = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.NetworkManager"), path,
                                                          QStringLiteral("org.freedesktop.DBus.Properties"),
                                                          QStringLiteral("Get"));
        get << QStringLiteral("org.freedesktop.NetworkManager.Device.Wireless") << QStringLiteral("Bitrate");
        const QDBusMessage reply = bus.call(get, QDBus::Block, 500);
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
            return 0;
        const uint kbps = reply.arguments().constFirst().value<QDBusVariant>().variant().toUInt();
        return static_cast<int>(kbps / 1000);
    }
}

NetworkingPage::NetworkingPage(QWidget *parent) : QWidget(parent)
{
    // Windows 7: 9, 13, 7 and 2 px inside the page border, 7 px between
    // the graphs and the table
    auto *layout = new QVBoxLayout(this);
    SetTabPageMargins(layout, this, 9, 13, 7, 2);
    layout->setSpacing(Scaled(this, 7));

    this->m_empty = new QLabel(tr("No Active Network Adapters Found."), this);
    this->m_empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(this->m_empty, 1);
    this->m_graphsHost = new QWidget(this);
    this->m_graphsLayout = new QGridLayout(this->m_graphsHost);
    this->m_graphsLayout->setContentsMargins(0, 0, 0, 0);
    this->m_graphsLayout->setSpacing(Scaled(this, 7));
    layout->addWidget(this->m_graphsHost, 3);

    this->m_table = new QTreeWidget(this);
    HeaderView::Install(this->m_table);
    this->m_table->setRootIsDecorated(false);
    this->m_table->setUniformRowHeights(true);
    this->m_table->setAllColumnsShowFocus(true);
    // Sorted by Adapter Name, as on Windows 7
    this->m_table->setSortingEnabled(true);
    this->m_table->sortByColumn(ColName, Qt::AscendingOrder);
    this->m_table->setColumnCount(ColCount);
    this->m_table->setHeaderLabels({
        tr("Adapter Name"), tr("Network Utilization"), tr("Link Speed"), tr("State"),
        tr("Adapter Description"), tr("Bytes Sent Throughput"), tr("Bytes Received Throughput"),
        tr("Bytes Throughput"), tr("Bytes Sent"), tr("Bytes Received"), tr("Bytes"),
        tr("Bytes Sent Per Interval"), tr("Bytes Received Per Interval"), tr("Bytes Per Interval") });
    QHeaderView *header = this->m_table->header();
    header->setStretchLastSection(false);
    header->setSectionsMovable(true);
    header->setMinimumSectionSize(30);
    this->m_table->setColumnWidth(ColName, Scaled(this, 100));
    this->m_table->setColumnWidth(ColUtilization, Scaled(this, 96));
    this->m_table->setColumnWidth(ColLinkSpeed, Scaled(this, 60));
    this->m_table->setColumnWidth(ColState, Scaled(this, 90));
    ShowColumnLines(this->m_table, header);
    this->m_columnFitter = FitColumnsWhenShown(this->m_table, header,
        { { ColName, 100 }, { ColUtilization, 96 }, { ColLinkSpeed, 60 }, { ColState, 90 } });
    for (int c = ColDescription; c < ColCount; ++c)
    {
        this->m_table->setColumnWidth(c, 110);
        header->setSectionHidden(c, true);
    }
    for (int c : { int(ColUtilization), int(ColLinkSpeed), int(ColSentThroughput), int(ColReceivedThroughput),
                   int(ColThroughput), int(ColSent), int(ColReceived), int(ColBytes), int(ColSentInterval),
                   int(ColReceivedInterval), int(ColBytesInterval) })
        this->m_table->headerItem()->setTextAlignment(c, Qt::AlignLeft | Qt::AlignVCenter);
    layout->addWidget(this->m_table, 1);

    this->m_timer = new QTimer(this);
    this->m_timer->setInterval(1000);
    connect(this->m_timer, &QTimer::timeout, this, [this]() { if (!CFG->RefreshPaused) this->sample(); });
    this->m_clock.start();

    this->discover();
}

NetworkingPage::~NetworkingPage() = default;

QHeaderView *NetworkingPage::Header() const
{
    return this->m_table->header();
}

QByteArray NetworkingPage::SaveHeaderState() const
{
    // Nothing to keep before the columns got their Windows 7 widths
    return this->m_columnFitter ? QByteArray() : this->m_table->header()->saveState();
}

void NetworkingPage::RestoreHeaderState(const QByteArray &state)
{
    // Saved widths win over the Windows 7 defaults
    if (!state.isEmpty() && this->m_table->header()->restoreState(state))
        delete this->m_columnFitter;
}

void NetworkingPage::SetActive(bool active)
{
    this->m_active = active;
    this->updateTimer();
}

void NetworkingPage::SetAlwaysActive(bool always)
{
    this->m_alwaysActive = always;
    this->updateTimer();
}

void NetworkingPage::SetInterval(int ms)
{
    this->m_timer->setInterval(qMax(250, ms));
}

void NetworkingPage::updateTimer()
{
    const bool run = this->m_active || this->m_alwaysActive;
    if (run && !this->m_timer->isActive())
    {
        this->sample();
        this->m_timer->start();
    } else if (!run)
    {
        this->m_timer->stop();
    }
}

void NetworkingPage::RefreshNow()
{
    this->sample();
}

void NetworkingPage::SetHistory(bool sent, bool received, bool total)
{
    this->m_showSent = sent;
    this->m_showReceived = received;
    this->m_showTotal = total;
    this->updateGraphSeries();
}

void NetworkingPage::discover()
{
    // Physical adapters only: they have a device link (virtual bridges,
    // veth pairs and tunnels do not), like the list Windows shows.
    QStringList wired, wireless;
    const QDir dir(QStringLiteral("/sys/class/net"));
    const QStringList names = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System, QDir::Name);
    for (const QString &name : names)
    {
        if (name == QLatin1String("lo"))
            continue;
        const QString base = dir.filePath(name);
        if (!QFileInfo::exists(base + QStringLiteral("/device")))
            continue;
        if (QFileInfo::exists(base + QStringLiteral("/wireless")) || QFileInfo::exists(base + QStringLiteral("/phy80211")))
            wireless << name;
        else
            wired << name;
    }

    const bool empty = wired.isEmpty() && wireless.isEmpty();
    this->m_empty->setVisible(empty);
    this->m_graphsHost->setVisible(!empty);
    this->m_table->setVisible(!empty);

    QStringList current;
    for (const auto &a : this->m_adapters)
        current << a->Interface;
    if (current == wired + wireless)
        return;

    // Keep the history of adapters that are still there
    std::vector<std::unique_ptr<Adapter>> old;
    old.swap(this->m_adapters);
    auto take = [&old](const QString &iface) -> std::unique_ptr<Adapter>
    {
        for (auto &a : old)
            if (a && a->Interface == iface)
                return std::move(a);
        return std::make_unique<Adapter>();
    };
    auto add = [&](const QStringList &list, bool isWireless)
    {
        const QString baseName = isWireless ? tr("Wireless Network Connection") : tr("Local Area Connection");
        for (int i = 0; i < list.size(); ++i)
        {
            std::unique_ptr<Adapter> a = take(list.at(i));
            a->Interface = list.at(i);
            a->Wireless = isWireless;
            a->Name = i == 0 ? baseName : QStringLiteral("%1 %2").arg(baseName).arg(i + 1);
            const QString driver = QFileInfo(QStringLiteral("/sys/class/net/%1/device/driver").arg(a->Interface)).symLinkTarget();
            a->Description = driver.isEmpty() ? a->Interface
                                              : QStringLiteral("%1 (%2)").arg(a->Interface, QFileInfo(driver).fileName());
            this->m_adapters.push_back(std::move(a));
        }
    };
    add(wired, false);
    add(wireless, true);
    for (auto &a : old)
        if (a)
        {
            delete a->Box;
            delete a->Item;
        }

    this->refreshLinkSpeeds();
    this->rebuildGraphs();
    this->updateTable();
}

void NetworkingPage::refreshLinkSpeeds()
{
    for (auto &a : this->m_adapters)
    {
        const QByteArray state = readSysFile(QStringLiteral("/sys/class/net/%1/operstate").arg(a->Interface));
        const QByteArray carrier = readSysFile(QStringLiteral("/sys/class/net/%1/carrier").arg(a->Interface));
        a->Connected = state == "up" && (carrier.isEmpty() || carrier == "1");
        int mbps = 0;
        if (a->Connected)
        {
            bool ok = false;
            mbps = readSysFile(QStringLiteral("/sys/class/net/%1/speed").arg(a->Interface)).toInt(&ok);
            if (!ok || mbps <= 0)
                mbps = a->Wireless ? networkManagerBitrateMbps(a->Interface) : 0;
        }
        a->LinkMbps = qMax(0, mbps);
    }
}

void NetworkingPage::rebuildGraphs()
{
    while (QLayoutItem *old = this->m_graphsLayout->takeAt(0))
        delete old;   // the layout item only; the group boxes are placed again below
    const int count = static_cast<int>(this->m_adapters.size());
    const int columns = count <= 1 ? 1 : 2;
    for (int i = 0; i < count; ++i)
    {
        Adapter *a = this->m_adapters.at(i).get();
        if (!a->Box)
        {
            a->Box = new QGroupBox(a->Name, this->m_graphsHost);
            auto *boxLayout = new QVBoxLayout(a->Box);
            boxLayout->setContentsMargins(Scaled(this, 6), 4, Scaled(this, 7), 6);
            a->Graph = new HistoryGraph(a->Box);
            a->Graph->SetMaximum(1.0);
            a->Graph->SetScaleLabels({ scaleText(1.0), scaleText(0.5), scaleText(0.0) });
            boxLayout->addWidget(a->Graph);
        }
        a->Box->setTitle(a->Name);
        a->Box->setToolTip(a->Description);
        this->m_graphsLayout->addWidget(a->Box, i / columns, i % columns);
    }
    this->updateGraphSeries();
}

void NetworkingPage::updateGraphSeries()
{
    for (auto &a : this->m_adapters)
    {
        if (!a->Graph)
            continue;
        // Total is drawn last: it covers the other two, as on Windows
        QVector<HistoryGraph::Series> series;
        if (this->m_showSent)
            series.append({ &a->Sent, Colors::NetworkSent(), 1.0 });
        if (this->m_showReceived)
            series.append({ &a->Received, Colors::NetworkReceived(), 1.0 });
        if (this->m_showTotal)
            series.append({ &a->Total, Colors::NetworkTotal(), 1.0 });
        a->Graph->SetSeries(series);
    }
}

void NetworkingPage::sample()
{
    if (++this->m_samplesSinceSpeedCheck >= 30)
    {
        this->m_samplesSinceSpeedCheck = 0;
        this->discover();
        this->refreshLinkSpeeds();
    } else if (this->m_samplesSinceSpeedCheck % 5 == 0)
    {
        this->refreshLinkSpeeds();
    }

    QHash<QString, QPair<quint64, quint64>> counters;
    QFile file(QStringLiteral("/proc/net/dev"));
    if (file.open(QIODevice::ReadOnly))
    {
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (int i = 2; i < lines.size(); ++i)
        {
            const QByteArray &line = lines.at(i);
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            const QList<QByteArray> fields = line.mid(colon + 1).simplified().split(' ');
            if (fields.size() < 9)
                continue;
            counters.insert(QString::fromLatin1(line.left(colon).trimmed()),
                            qMakePair(fields.at(0).toULongLong(), fields.at(8).toULongLong()));
        }
    }

    const qint64 now = this->m_clock.elapsed();
    const qint64 dtMs = this->m_lastSampleMs >= 0 ? now - this->m_lastSampleMs : 0;
    this->m_lastSampleMs = now;

    for (auto &a : this->m_adapters)
    {
        const auto it = counters.constFind(a->Interface);
        if (it == counters.constEnd())
            continue;
        const quint64 rx = it->first, tx = it->second;
        if (!a->HavePrevious)
        {
            a->StartRx = rx;
            a->StartTx = tx;
        } else if (dtMs > 0)
        {
            a->IntervalRx = rx >= a->PrevRx ? rx - a->PrevRx : 0;
            a->IntervalTx = tx >= a->PrevTx ? tx - a->PrevTx : 0;
            const double linkBitsPerSecond = a->LinkMbps * 1e6;
            auto percent = [&](quint64 bytes)
            {
                if (linkBitsPerSecond <= 0.0)
                    return 0.0;
                return qBound(0.0, bytes * 8.0 * 1000.0 / dtMs / linkBitsPerSecond * 100.0, 100.0);
            };
            a->RxPercent = percent(a->IntervalRx);
            a->TxPercent = percent(a->IntervalTx);
            a->Received.Push(a->RxPercent);
            a->Sent.Push(a->TxPercent);
            a->Total.Push(qMin(100.0, a->RxPercent + a->TxPercent));
            if (a->Graph)
                a->Graph->Advance();
        }
        a->PrevRx = rx;
        a->PrevTx = tx;
        a->HavePrevious = true;
    }

    // Rescale each graph to what is visible
    for (auto &a : this->m_adapters)
    {
        if (!a->Graph)
            continue;
        const int visible = qMax(1, a->Graph->width() / 2);
        double maximum = 0.0;
        auto scan = [&](const HistoryBuffer &b)
        {
            const int n = b.Size();
            for (int i = qMax(0, n - visible); i < n; ++i)
                maximum = qMax(maximum, b.At(i));
        };
        if (this->m_showSent)
            scan(a->Sent);
        if (this->m_showReceived)
            scan(a->Received);
        if (this->m_showTotal)
            scan(a->Total);
        const double scale = scaleFor(maximum);
        if (!qFuzzyCompare(scale, a->Graph->Maximum()))
            a->Graph->SetMaximum(scale);
        a->Graph->SetScaleLabels({ scaleText(scale), scaleText(scale / 2.0), scaleText(0.0) });
    }

    this->updateTable();
}

void NetworkingPage::updateTable()
{
    const QLocale locale;
    for (auto &a : this->m_adapters)
    {
        if (!a->Item)
        {
            a->Item = new QTreeWidgetItem(this->m_table);
            for (int c : { int(ColUtilization), int(ColLinkSpeed), int(ColSentThroughput), int(ColReceivedThroughput),
                           int(ColThroughput), int(ColSent), int(ColReceived), int(ColBytes), int(ColSentInterval),
                           int(ColReceivedInterval), int(ColBytesInterval) })
                a->Item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
        }
        QTreeWidgetItem *item = a->Item;
        const quint64 sent = a->HavePrevious ? a->PrevTx - a->StartTx : 0;
        const quint64 received = a->HavePrevious ? a->PrevRx - a->StartRx : 0;
        const QString values[ColCount] =
        {
            a->Name,
            percentText(a->RxPercent + a->TxPercent),
            linkSpeedText(a->LinkMbps),
            a->Connected ? tr("Connected") : tr("Disconnected"),
            a->Description,
            percentText(a->TxPercent),
            percentText(a->RxPercent),
            percentText(a->RxPercent + a->TxPercent),
            locale.toString(sent),
            locale.toString(received),
            locale.toString(sent + received),
            locale.toString(a->IntervalTx),
            locale.toString(a->IntervalRx),
            locale.toString(a->IntervalTx + a->IntervalRx),
        };
        for (int c = 0; c < ColCount; ++c)
            if (item->text(c) != values[c])
                item->setText(c, values[c]);
        item->setToolTip(ColName, a->Description);
    }
}

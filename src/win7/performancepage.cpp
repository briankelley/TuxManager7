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

#include "performancepage.h"
#include "win7views.h"
#include "win7widgets.h"
#include "../metrics.h"

#include <QFile>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>

using namespace Win7;

namespace
{
    //! /proc/meminfo in kB
    QHash<QByteArray, qint64> readMeminfo()
    {
        QHash<QByteArray, qint64> values;
        QFile file(QStringLiteral("/proc/meminfo"));
        if (!file.open(QIODevice::ReadOnly))
            return values;
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (const QByteArray &line : lines)
        {
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            const QList<QByteArray> parts = line.mid(colon + 1).simplified().split(' ');
            if (!parts.isEmpty())
                values.insert(line.left(colon), parts.first().toLongLong());
        }
        return values;
    }

    QByteArray readFirstLine(const char *path)
    {
        QFile file(QString::fromLatin1(path));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readLine().trimmed();
    }

    //! Windows 7 shows used memory as "670 MB" or "1.08 GB".
    QString formatMemory(qint64 kb)
    {
        const double mb = kb / 1024.0;
        if (mb < 1000.0)
            return QStringLiteral("%1 MB").arg(qRound(mb));
        const double gb = mb / 1024.0;
        return QStringLiteral("%1 GB").arg(gb, 0, 'f', gb < 10.0 ? 2 : 1);
    }

    //! Up Time as days:hours:minutes:seconds, e.g. 3:20:41:00
    QString formatUptime(qint64 seconds)
    {
        const qint64 days = seconds / 86400;
        const int hours = static_cast<int>((seconds / 3600) % 24);
        const int minutes = static_cast<int>((seconds / 60) % 60);
        const int secs = static_cast<int>(seconds % 60);
        return QStringLiteral("%1:%2:%3:%4").arg(days)
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }

    QGroupBox *makeGraphGroup(const QString &title, QWidget *parent)
    {
        auto *group = new QGroupBox(title, parent);
        auto *layout = new QVBoxLayout(group);
        layout->setContentsMargins(6, 4, 6, 6);
        layout->setSpacing(0);
        return group;
    }
}

PerformancePage::PerformancePage(QWidget *parent) : QWidget(parent)
{
    // Windows 7: 15, 12, 13 and 15 px inside the page border, 15 px between
    // the meters and the history graphs
    auto *grid = new QGridLayout(this);
    SetTabPageMargins(grid, this, 15, 12, 13, 15);
    grid->setHorizontalSpacing(Scaled(this, 15));
    grid->setVerticalSpacing(6);

    QGroupBox *cpuBox = makeGraphGroup(tr("CPU Usage"), this);
    this->m_cpuMeter = new Meter(cpuBox);
    cpuBox->layout()->addWidget(this->m_cpuMeter);
    cpuBox->setFixedWidth(Scaled(this, 90));

    QGroupBox *cpuHistoryBox = makeGraphGroup(tr("CPU Usage History"), this);
    this->m_cpuGraphsHost = new QWidget(cpuHistoryBox);
    this->m_cpuGraphsLayout = new QGridLayout(this->m_cpuGraphsHost);
    this->m_cpuGraphsLayout->setContentsMargins(0, 0, 0, 0);
    this->m_cpuGraphsLayout->setSpacing(4);
    cpuHistoryBox->layout()->addWidget(this->m_cpuGraphsHost);

    QGroupBox *memoryBox = makeGraphGroup(tr("Memory"), this);
    this->m_memoryMeter = new Meter(memoryBox);
    memoryBox->layout()->addWidget(this->m_memoryMeter);
    memoryBox->setFixedWidth(Scaled(this, 90));

    QGroupBox *memoryHistoryBox = makeGraphGroup(tr("Physical Memory Usage History"), this);
    this->m_memoryGraph = new HistoryGraph(memoryHistoryBox);
    memoryHistoryBox->layout()->addWidget(this->m_memoryGraph);
    this->m_memoryGraph->SetSeries({ { &Metrics::GetMemory()->MemHistory(), Colors::MemoryLine(), 1.0 } });

    grid->addWidget(cpuBox, 0, 0);
    grid->addWidget(cpuHistoryBox, 0, 1);
    grid->addWidget(memoryBox, 1, 0);
    grid->addWidget(memoryHistoryBox, 1, 1);
    grid->setRowStretch(0, 1);
    grid->setRowStretch(1, 1);
    grid->setColumnStretch(1, 1);

    // ── Figures ──────────────────────────────────────────────────────────────
    // Two equal columns 13 px apart filling the page, as on Windows 7
    auto makeFigureGroup = [this](const QString &title, QGridLayout **gridOut)
    {
        auto *group = new QGroupBox(title, this);
        auto *g = new QGridLayout(group);
        g->setContentsMargins(6, 2, 8, 4);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(0);
        g->setColumnStretch(1, 1);
        *gridOut = g;
        return group;
    };

    QGridLayout *g = nullptr;
    QGroupBox *physical = makeFigureGroup(tr("Physical Memory (MB)"), &g);
    this->m_values.insert(QStringLiteral("Total"), this->addStat(g, 0, tr("Total")));
    this->m_values.insert(QStringLiteral("Cached"), this->addStat(g, 1, tr("Cached")));
    this->m_values.insert(QStringLiteral("Available"), this->addStat(g, 2, tr("Available")));
    this->m_values.insert(QStringLiteral("Free"), this->addStat(g, 3, tr("Free")));

    QGroupBox *kernel = makeFigureGroup(tr("Kernel Memory (MB)"), &g);
    this->m_values.insert(QStringLiteral("Paged"), this->addStat(g, 0, tr("Paged")));
    this->m_values.insert(QStringLiteral("Nonpaged"), this->addStat(g, 1, tr("Nonpaged")));

    QGroupBox *system = makeFigureGroup(tr("System"), &g);
    this->m_values.insert(QStringLiteral("Handles"), this->addStat(g, 0, tr("Handles")));
    this->m_values.insert(QStringLiteral("Threads"), this->addStat(g, 1, tr("Threads")));
    this->m_values.insert(QStringLiteral("Processes"), this->addStat(g, 2, tr("Processes")));
    this->m_values.insert(QStringLiteral("Up Time"), this->addStat(g, 3, tr("Up Time")));
    this->m_values.insert(QStringLiteral("Commit"), this->addStat(g, 4, tr("Commit (MB)")));

    // Windows 7: the button spans the right column, 16 px below "System"
    auto *resourceMonitor = new ShieldButton(tr("&Resource Monitor..."), this);
    connect(resourceMonitor, &QPushButton::clicked, this, &PerformancePage::resourceMonitorRequested);

    auto *left = new QVBoxLayout();
    left->setSpacing(2);
    left->addWidget(physical);
    left->addWidget(kernel);
    left->addStretch(1);
    auto *right = new QVBoxLayout();
    right->setSpacing(Scaled(this, 16));
    right->addWidget(system);
    right->addWidget(resourceMonitor);
    right->addStretch(1);
    auto *figures = new QHBoxLayout();
    figures->setSpacing(Scaled(this, 13));
    figures->addLayout(left, 1);
    figures->addLayout(right, 1);
    grid->addLayout(figures, 2, 0, 1, 2);

    this->rebuildCpuGraphs();
}

QLabel *PerformancePage::addStat(QGridLayout *grid, int row, const QString &label)
{
    auto *name = new QLabel(label, grid->parentWidget());
    auto *value = new QLabel(QStringLiteral("0"), grid->parentWidget());
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grid->addWidget(name, row, 0);
    grid->addWidget(value, row, 1);
    return value;
}

void PerformancePage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    // Threads and Processes need a /proc walk; only while the tab is shown
    Metrics::Get()->SetProcessStatsEnabled(active);
    if (active)
    {
        // Populate these counters on first display, even with updates paused.
        if (!Metrics::GetKernel()->ProcessCount())
            Metrics::GetKernel()->Sample();
        this->OnSample();
    }
}

void PerformancePage::SetOneGraphPerCpu(bool perCpu)
{
    if (this->m_perCpu == perCpu)
        return;
    this->m_perCpu = perCpu;
    this->rebuildCpuGraphs();
}

void PerformancePage::SetShowKernelTimes(bool show)
{
    if (this->m_showKernel == show)
        return;
    this->m_showKernel = show;
    this->rebuildCpuGraphs();
}

void PerformancePage::rebuildCpuGraphs()
{
    qDeleteAll(this->m_cpuGraphs);
    this->m_cpuGraphs.clear();

    CPU *cpu = Metrics::GetCPU();
    const int count = this->m_perCpu ? qMax(1, cpu->CoreCount()) : 1;
    // Windows 7 keeps the graphs in rows of up to eight
    const int rows = (count + 7) / 8;
    const int columns = (count + rows - 1) / rows;
    for (int i = 0; i < count; ++i)
    {
        auto *graph = new HistoryGraph(this->m_cpuGraphsHost);
        QVector<HistoryGraph::Series> series;
        if (this->m_perCpu && cpu->CoreCount() > 0)
        {
            series.append({ &cpu->CoreHistory(i), Colors::CpuLine(), 1.0 });
            if (this->m_showKernel)
                series.append({ &cpu->CoreKernelHistory(i), Colors::KernelLine(), 1.0 });
        } else
        {
            series.append({ &cpu->CpuHistory(), Colors::CpuLine(), 1.0 });
            if (this->m_showKernel)
                series.append({ &cpu->CpuKernelHistory(), Colors::KernelLine(), 1.0 });
        }
        graph->SetSeries(series);
        this->m_cpuGraphsLayout->addWidget(graph, i / columns, i % columns);
        this->m_cpuGraphs.append(graph);
    }
}

void PerformancePage::OnSample()
{
    CPU *cpu = Metrics::GetCPU();
    Memory *memory = Metrics::GetMemory();

    if (this->m_perCpu && cpu->CoreCount() > 0 && this->m_cpuGraphs.size() != cpu->CoreCount())
        this->rebuildCpuGraphs();

    for (HistoryGraph *graph : std::as_const(this->m_cpuGraphs))
        graph->Advance();
    this->m_memoryGraph->Advance();

    if (!this->m_active)
        return;

    const double cpuPercent = cpu->CpuPercent();
    this->m_cpuMeter->SetValue(cpuPercent / 100.0, QStringLiteral("%1 %").arg(qRound(cpuPercent)));

    const qint64 totalKb = memory->MemTotalKb();
    const qint64 usedKb = qMax<qint64>(0, totalKb - memory->MemAvailKb());
    this->m_memoryMeter->SetValue(totalKb > 0 ? double(usedKb) / double(totalKb) : 0.0, formatMemory(usedKb));

    this->updateFigures();
}

void PerformancePage::updateFigures()
{
    const QHash<QByteArray, qint64> mi = readMeminfo();
    auto mb = [&mi](const char *key) { return mi.value(key) / 1024; };
    auto set = [this](const char *key, const QString &text)
    {
        if (QLabel *label = this->m_values.value(QString::fromLatin1(key)))
            if (label->text() != text)
                label->setText(text);
    };

    set("Total", QString::number(mb("MemTotal")));
    const qint64 cachedKb = mi.value("Cached") + mi.value("Buffers") + mi.value("SReclaimable") - mi.value("Shmem");
    set("Cached", QString::number(qMax<qint64>(0, cachedKb) / 1024));
    set("Available", QString::number(mb("MemAvailable")));
    set("Free", QString::number(mb("MemFree")));
    // Reclaimable kernel caches can be given back like paged pool; the rest stays resident
    set("Paged", QString::number(mb("SReclaimable")));
    set("Nonpaged", QString::number((mi.value("SUnreclaim") + mi.value("KernelStack") + mi.value("PageTables")) / 1024));

    // Allocated file handles (first field of file-nr)
    const QByteArray fileNr = readFirstLine("/proc/sys/fs/file-nr");
    set("Handles", QString::fromLatin1(fileNr.simplified().split(' ').value(0)));
    Kernel *kernel = Metrics::GetKernel();
    set("Threads", QString::number(kernel->ThreadCount()));
    set("Processes", QString::number(kernel->ProcessCount()));
    const QByteArray uptime = readFirstLine("/proc/uptime");
    set("Up Time", formatUptime(static_cast<qint64>(uptime.split(' ').value(0).toDouble())));
    // Windows' commit limit is RAM plus page files: here RAM plus swap
    set("Commit", QStringLiteral("%1 / %2").arg(mb("Committed_AS")).arg((mi.value("MemTotal") + mi.value("SwapTotal")) / 1024));
}

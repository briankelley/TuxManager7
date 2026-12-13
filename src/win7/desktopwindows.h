// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WIN7_DESKTOPWINDOWS_H
#define WIN7_DESKTOPWINDOWS_H

#include "kwinwindows.h"

namespace Win7
{
    //! Keep KWin as the preferred backend, including on Plasma Wayland.
    class DesktopWindows
    {
        public:
            enum Command { Activate, Close, Minimize, Maximize, Front, TileHorizontal, TileVertical, Cascade };

            static bool List(QList<WindowEntry> &windows);
            static void Run(Command command, const QStringList &ids);
            static qint64 ProcessId(const QString &id);
    };
}

#endif

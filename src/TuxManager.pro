QT       += core gui dbus

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17
TARGET = taskmgr

# Optional EWMH support for Cinnamon and other X11 window managers.
qtConfig(xcb):packagesExist(xcb) {
    CONFIG += link_pkgconfig
    PKGCONFIG += xcb
    DEFINES += HAVE_XCB
}
SOURCES += win7/desktopwindows.cpp
HEADERS += win7/desktopwindows.h

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    aboutdialog.cpp \
    colorschemedialog.cpp \
    colorscheme.cpp \
    i18n.cpp \
    main.cpp \
    mainwindow.cpp \
    metrics.cpp \
    misc.cpp \
    system/cpu.cpp \
    system/gpu.cpp \
    system/gpu/amdsmibackend.cpp \
    system/gpu/drmbackend.cpp \
    system/gpu/intelsysmanbackend.cpp \
    system/gpu/nvmlbackend.cpp \
    system/kernel.cpp \
    system/memory.cpp \
    system/network.cpp \
    system/storage.cpp \
    system/swap.cpp \
    ui/widgetstyle.cpp \
    ui/uihelper.cpp \
    configuration.cpp \
    logger.cpp \
    processeswidget.cpp \
    performancewidget.cpp \
    runtaskdialog.cpp \
    userswidget.cpp \
    serviceswidget.cpp \
    os/proc.cpp \
    os/appregistry.cpp \
    os/process.cpp \
    os/processactivity.cpp \
    os/processrefreshservice.cpp \
    os/processtreemodel.cpp \
    os/processmodel.cpp \
    os/processfilterproxy.cpp \
    os/processhelper.cpp \
    os/service.cpp \
    os/servicemodel.cpp \
    os/servicefilterproxy.cpp \
    os/servicehelper.cpp \
    perf/graphwidget.cpp \
    perf/sidepanelitem.cpp \
    perf/sidepanel.cpp \
    perf/sidepanelgroup.cpp \
    perf/sidepanelorderdialog.cpp \
    perf/cpugrapharea.cpp \
    perf/cpudetailwidget.cpp \
    perf/diskdetailwidget.cpp \
    perf/networkdetailwidget.cpp \
    perf/gpudetailwidget.cpp \
    perf/swapgrapharea.cpp \
    perf/swapdetailwidget.cpp \
    perf/memorybar.cpp \
    perf/memorydetailwidget.cpp \
    win7/applicationspage.cpp \
    win7/apptheme.cpp \
    win7/kwinwindows.cpp \
    win7/networkingpage.cpp \
    win7/performancepage.cpp \
    win7/processactions.cpp \
    win7/selectcolumnsdialog.cpp \
    win7/userspage.cpp \
    win7/win7views.cpp \
    win7/win7widgets.cpp \
    win11/apphistorypage.cpp \
    win11/perfpage.cpp \
    win11/processespage.cpp \
    win11/settingspage.cpp \
    win11/shell.cpp \
    win11/startuppage.cpp \
    win11/startupimpact.cpp \
    win11/win11widgets.cpp

HEADERS += \
    aboutdialog.h \
    colorschemedialog.h \
    colorscheme.h \
    globals.h \
    i18n.h \
    mainwindow.h \
    metrics.h \
    misc.h \
    system/cpu.h \
    system/gpu.h \
    system/gpu/amdsmibackend.h \
    system/gpu/drmbackend.h \
    system/gpu/intelsysmanbackend.h \
    system/gpu/nvmlbackend.h \
    system/kernel.h \
    system/memory.h \
    system/network.h \
    system/storage.h \
    system/swap.h \
    ui/widgetstyle.h \
    ui/uihelper.h \
    configuration.h \
    historybuffer.h \
    logger.h \
    processeswidget.h \
    performancewidget.h \
    runtaskdialog.h \
    userswidget.h \
    serviceswidget.h \
    os/proc.h \
    os/appregistry.h \
    os/process.h \
    os/processactivity.h \
    os/processrefreshservice.h \
    os/processtreemodel.h \
    os/processmodel.h \
    os/processfilterproxy.h \
    os/processhelper.h \
    os/service.h \
    os/servicemodel.h \
    os/servicefilterproxy.h \
    os/servicehelper.h \
    perf/graphwidget.h \
    perf/sidepanelitem.h \
    perf/sidepanel.h \
    perf/sidepanelgroup.h \
    perf/sidepanelorderdialog.h \
    perf/cpugrapharea.h \
    perf/cpudetailwidget.h \
    perf/diskdetailwidget.h \
    perf/networkdetailwidget.h \
    perf/gpudetailwidget.h \
    perf/swapgrapharea.h \
    perf/swapdetailwidget.h \
    perf/memorybar.h \
    perf/memorydetailwidget.h \
    win7/applicationspage.h \
    win7/apptheme.h \
    win7/kwinwindows.h \
    win7/networkingpage.h \
    win7/performancepage.h \
    win7/processactions.h \
    win7/selectcolumnsdialog.h \
    win7/userspage.h \
    win7/win7views.h \
    win7/win7widgets.h \
    win11/apphistorypage.h \
    win11/perfpage.h \
    win11/processespage.h \
    win11/settingspage.h \
    win11/shell.h \
    win11/startuppage.h \
    win11/startupimpact.h \
    win11/win11widgets.h

FORMS += \
    aboutdialog.ui \
    colorschemedialog.ui \
    processeswidget.ui \
    performancewidget.ui \
    runtaskdialog.ui \
    userswidget.ui \
    serviceswidget.ui \
    perf/sidepanelorderdialog.ui \
    perf/cpudetailwidget.ui \
    perf/diskdetailwidget.ui \
    perf/networkdetailwidget.ui \
    perf/gpudetailwidget.ui \
    perf/swapdetailwidget.ui \
    perf/memorydetailwidget.ui

RESOURCES += \
    resources.qrc

# ── Translations ──────────────────────────────────────────────────────────────
# Qt Linguist machinery: the .ts files in TRANSLATIONS are compiled into .qm at
# build time (lrelease) and embedded into the binary under :/i18n/. That keeps
# the translations working no matter where the application is installed from.
TRANSLATIONS += \
    translations/tux-manager_zh_CN.ts \
    translations/tux-manager_cs_CZ.ts \
    translations/tux-manager_pt_BR.ts

CONFIG += lrelease embed_translations

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

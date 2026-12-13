// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktopwindows.h"

#ifdef HAVE_XCB
#include <QGuiApplication>
#include <QElapsedTimer>
#include <QSocketNotifier>
#include <QImage>
#include <QScreen>
#include <QWindow>

#include <xcb/xcb.h>
#include <cstdlib>
#include <memory>

using namespace Win7;

namespace
{
    // Use Qt's connection. Never take events off its queue or change its masks.
    xcb_connection_t *connection()
    {
        auto *native = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
        return native ? native->connection() : nullptr;
    }

    xcb_atom_t atom(const QByteArray &name)
    {
        static QHash<QByteArray, xcb_atom_t> atoms;
        if (!atoms.contains(name))
        {
            auto *c = connection();
            auto *reply = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, name.size(), name.constData()), nullptr);
            if (!reply)
                return XCB_NONE;
            atoms.insert(name, reply->atom);
            std::free(reply);
        }
        return atoms.value(name);
    }

    xcb_window_t root()
    {
        return xcb_setup_roots_iterator(xcb_get_setup(connection())).data->root;
    }

    using Property = std::unique_ptr<xcb_get_property_reply_t, decltype(&std::free)>;

    Property property(xcb_window_t window, const char *name, xcb_atom_t type, uint32_t limit)
    {
        auto *c = connection();
        const auto cookie = xcb_get_property(c, 0, window, atom(name), type, 0, limit);
        return Property(xcb_get_property_reply(c, cookie, nullptr), &std::free);
    }

    QList<uint32_t> numbers(xcb_window_t window, const char *name, xcb_atom_t type = XCB_ATOM_CARDINAL,
                            uint32_t limit = 128)
    {
        const auto reply = property(window, name, type, limit);
        if (!reply || reply->format != 32 || reply->type != type || !reply->value_len)
            return {};
        const auto *data = static_cast<const uint32_t *>(xcb_get_property_value(reply.get()));
        return {data, data + reply->value_len};
    }

    QString title(xcb_window_t window)
    {
        auto reply = property(window, "_NET_WM_NAME", atom("UTF8_STRING"), 4096);
        if (!reply || !reply->value_len)
            reply = property(window, "WM_NAME", XCB_ATOM_ANY, 4096);
        if (!reply || reply->format != 8)
            return {};
        const auto *data = static_cast<const char *>(xcb_get_property_value(reply.get()));
        return reply->type == XCB_ATOM_STRING ? QString::fromLatin1(data, reply->value_len)
                                              : QString::fromUtf8(data, reply->value_len);
    }

    QIcon icon(xcb_window_t window)
    {
        // Each _NET_WM_ICON entry contains width, height, then ARGB pixels.
        // Bound both the property read and the dimensions before multiplying.
        const auto reply = property(window, "_NET_WM_ICON", XCB_ATOM_CARDINAL, 256 * 1024);
        if (reply && reply->format == 32 && reply->value_len)
        {
            auto *data = static_cast<const uint32_t *>(xcb_get_property_value(reply.get()));
            const auto *end = data + reply->value_len;
            QImage best;
            while (end - data >= 2)
            {
                const uint32_t width = *data++;
                const uint32_t height = *data++;
                if (!width || !height || width > 512 || height > 512 || width * height > end - data)
                    break;
                if (best.isNull() || std::abs(int(width) - 32) < std::abs(best.width() - 32))
                    best = QImage(reinterpret_cast<const uchar *>(data), width, height, QImage::Format_ARGB32);
                if (width == 32)
                    break;
                data += width * height;
            }
            if (!best.isNull())
                return QIcon(QPixmap::fromImage(best.copy()));
        }
        return QIcon::fromTheme(QStringLiteral("application-x-executable"));
    }

    // Window IDs can be recycled. Include the advertised owner in the key and
    // re-read it before sending a request. A PID is only a navigation hint.
    QString key(xcb_window_t window)
    {
        return QStringLiteral("x11:%1:%2").arg(window).arg(numbers(window, "_NET_WM_PID").value(0));
    }

    xcb_window_t resolve(const QString &id)
    {
        const auto window = id.section(':', 1, 1).toUInt();
        return window && key(window) == id ? window : XCB_NONE;
    }

    // _NET_WM_PING replies are sent to the root window. Subscribe on a
    // separate connection so neither Qt's event mask nor its queue changes.
    class WindowPings
    {
        public:
            WindowPings()
            {
                this->events = xcb_connect(nullptr, nullptr);
                if (xcb_connection_has_error(this->events))
                    return;
                const uint32_t mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY;
                const auto cookie = xcb_change_window_attributes_checked(this->events, root(), XCB_CW_EVENT_MASK, &mask);
                if (auto *error = xcb_request_check(this->events, cookie))
                {
                    std::free(error);
                    return;
                }
                auto *notifier = new QSocketNotifier(xcb_get_file_descriptor(this->events), QSocketNotifier::Read, qApp);
                QObject::connect(notifier, &QSocketNotifier::activated, notifier, [this, notifier]()
                {
                    while (auto *event = xcb_poll_for_event(this->events))
                    {
                        if ((event->response_type & 0x7f) == XCB_CLIENT_MESSAGE)
                        {
                            const auto *msg = reinterpret_cast<const xcb_client_message_event_t *>(event);
                            const auto *data = msg->data.data32;
                            if (msg->type == atom("WM_PROTOCOLS") && msg->format == 32
                                && data[0] == atom("_NET_WM_PING") && this->pending.value(data[2]).Token == data[1])
                                this->pending.remove(data[2]);
                        }
                        std::free(event);
                    }
                    if (xcb_connection_has_error(this->events))
                    {
                        notifier->setEnabled(false);
                        this->available = false;
                    }
                });
                this->clock.start();
                this->available = true;
            }

            ~WindowPings()
            {
                xcb_disconnect(this->events);
            }

            void Prune(const QList<uint32_t> &clients)
            {
                this->pending.removeIf([&clients](auto it) { return !clients.contains(it.key()); });
            }

            bool Responding(xcb_window_t window, const QString &id)
            {
                if (!this->available || !numbers(window, "WM_PROTOCOLS", XCB_ATOM_ATOM).contains(atom("_NET_WM_PING")))
                    return true;
                const qint64 now = this->clock.elapsed();
                const auto previous = this->pending.value(window);
                if (previous.Id == id)
                    return now - previous.Sent < 5000;

                xcb_client_message_event_t msg{};
                msg.response_type = XCB_CLIENT_MESSAGE;
                msg.format = 32;
                msg.window = window;
                msg.type = atom("WM_PROTOCOLS");
                msg.data.data32[0] = atom("_NET_WM_PING");
                msg.data.data32[1] = static_cast<uint32_t>(this->clock.msecsSinceReference() + now);
                msg.data.data32[2] = window;
                this->pending.insert(window, {id, now, msg.data.data32[1]});
                xcb_send_event(this->events, 0, window, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&msg));
                xcb_flush(this->events);
                return true;
            }

        private:
            struct Ping
            {
                QString Id;
                qint64 Sent;
                uint32_t Token;
            };
            xcb_connection_t *events;
            QHash<xcb_window_t, Ping> pending;
            QElapsedTimer clock;
            bool available { false };
    };

    bool listX11(QList<WindowEntry> &windows)
    {
        if (!connection() || !numbers(root(), "_NET_SUPPORTED", XCB_ATOM_ATOM, 4096).contains(atom("_NET_CLIENT_LIST")))
            return false;

        static WindowPings pings;
        const auto clients = numbers(root(), "_NET_CLIENT_LIST", XCB_ATOM_WINDOW, 65536);
        pings.Prune(clients);
        for (auto window : clients)
        {
            const auto types = numbers(window, "_NET_WM_WINDOW_TYPE", XCB_ATOM_ATOM);
            if (!types.isEmpty() && !types.contains(atom("_NET_WM_WINDOW_TYPE_NORMAL"))
                && !types.contains(atom("_NET_WM_WINDOW_TYPE_DIALOG")))
                continue;
            if (numbers(window, "_NET_WM_STATE", XCB_ATOM_ATOM).contains(atom("_NET_WM_STATE_SKIP_TASKBAR")))
                continue;
            const QString id = key(window);
            if (id.section(':', 2).toLongLong() == QCoreApplication::applicationPid())
                continue;
            const QString caption = title(window);
            if (!caption.isEmpty())
                windows.append({ id, caption, icon(window), pings.Responding(window, id) });
        }
        return true;
    }

    void request(xcb_window_t window, const char *name, uint32_t a, uint32_t b = 0, uint32_t c = 0,
                 uint32_t d = 0, uint32_t e = 0)
    {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.window = window;
        event.type = atom(name);
        event.data.data32[0] = a;
        event.data.data32[1] = b;
        event.data.data32[2] = c;
        event.data.data32[3] = d;
        event.data.data32[4] = e;
        xcb_send_event(connection(), 0, root(), XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<const char *>(&event));
    }

    void maximize(xcb_window_t window, bool on)
    {
        request(window, "_NET_WM_STATE", on ? 1 : 0, atom("_NET_WM_STATE_MAXIMIZED_HORZ"),
                atom("_NET_WM_STATE_MAXIMIZED_VERT"), 2);
    }

    void arrange(xcb_window_t window, DesktopWindows::Command command, int index, int count)
    {
        auto *screen = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow()->screen()
                                                       : QGuiApplication::primaryScreen();
        const QRect work = screen->availableGeometry();
        const qreal scale = screen->devicePixelRatio();
        const int width = qRound(work.width() * scale);
        const int height = qRound(work.height() * scale);
        QRect rect(work.x(), work.y(), width, height);
        if (command == DesktopWindows::TileHorizontal)
        {
            rect.setY(work.y() + height * index / count);
            rect.setBottom(work.y() + height * (index + 1) / count - 1);
        } else if (command == DesktopWindows::TileVertical)
        {
            rect.setX(work.x() + width * index / count);
            rect.setRight(work.x() + width * (index + 1) / count - 1);
        } else
        {
            const int step = qRound(26 * scale);
            const int offset = step * (index % qMax(1, qMin(width, height) / (step * 3)));
            rect = QRect(work.x() + offset, work.y() + offset, width * 2 / 3, height * 2 / 3);
        }

        auto frame = numbers(window, "_NET_FRAME_EXTENTS");
        for (auto &extent : frame)
            extent = qMin(extent, 4096u);
        const int w = rect.width() - int(frame.value(0)) - int(frame.value(1));
        const int h = rect.height() - int(frame.value(2)) - int(frame.value(3));
        maximize(window, false);
        // NorthWest gravity, x/y/width/height present, source = pager.
        request(window, "_NET_MOVERESIZE_WINDOW", XCB_GRAVITY_NORTH_WEST | (15 << 8) | (2 << 12),
                rect.x(), rect.y(), qMax(1, w), qMax(1, h));
    }

    void runX11(DesktopWindows::Command command, const QStringList &ids)
    {
        if (!connection())
            return;
        QList<xcb_window_t> windows;
        const auto managed = numbers(root(), "_NET_CLIENT_LIST", XCB_ATOM_WINDOW, 65536);
        for (const QString &id : ids)
        {
            const auto window = resolve(id);
            if (window && managed.contains(window))
                windows.append(window);
        }
        for (int i = 0; i < windows.size(); ++i)
        {
            const auto window = windows.at(i);
            if (command == DesktopWindows::Close)
                request(window, "_NET_CLOSE_WINDOW", XCB_CURRENT_TIME, 2);
            else if (command == DesktopWindows::Minimize)
                request(window, "WM_CHANGE_STATE", 3);  // ICCCM IconicState
            else
            {
                request(window, "_NET_ACTIVE_WINDOW", 2, XCB_CURRENT_TIME);
                if (command == DesktopWindows::Maximize)
                    maximize(window, true);
                if (command == DesktopWindows::TileHorizontal || command == DesktopWindows::TileVertical
                    || command == DesktopWindows::Cascade)
                    arrange(window, command, i, windows.size());
            }
        }
        xcb_flush(connection());
    }
}
#endif

using namespace Win7;

bool DesktopWindows::List(QList<WindowEntry> &windows)
{
    windows.clear();
    if (KWinWindows::Available())
    {
        windows = KWinWindows::List();
        return true;
    }
#ifdef HAVE_XCB
    return listX11(windows);
#else
    return false;
#endif
}

qint64 DesktopWindows::ProcessId(const QString &id)
{
#ifdef HAVE_XCB
    if (id.startsWith(QLatin1String("x11:")) && connection() && resolve(id))
        return id.section(':', 2).toInt();
#else
    Q_UNUSED(id);
#endif
    return 0;
}

void DesktopWindows::Run(Command command, const QStringList &ids)
{
    if (ids.isEmpty())
        return;
#ifdef HAVE_XCB
    if (ids.first().startsWith(QLatin1String("x11:")))
    {
        runX11(command, ids);
        return;
    }
#endif
    switch (command)
    {
        case Activate: KWinWindows::Activate(ids.first()); break;
        case Close:
            for (const QString &id : ids)
                KWinWindows::Close(id);
            break;
        case Minimize: KWinWindows::Minimize(ids); break;
        case Maximize: KWinWindows::Maximize(ids); break;
        case Front: KWinWindows::BringToFront(ids); break;
        case TileHorizontal: KWinWindows::TileHorizontally(ids); break;
        case TileVertical: KWinWindows::TileVertically(ids); break;
        case Cascade: KWinWindows::Cascade(ids); break;
    }
}

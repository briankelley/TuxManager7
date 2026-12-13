# TuxManager7

[![Türkçe](https://img.shields.io/badge/T%C3%BCrk%C3%A7e-c62828?style=for-the-badge)](README.tr.md)

A native Qt 6 task manager for Debian, Ubuntu and Linux Mint, with the six
tabs, menus and performance graphs of Windows 7. This fork extends
[BuggingDev/TuxManager7](https://github.com/BuggingDev/TuxManager7) with
X11 window controls for Cinnamon and other EWMH desktops, Debian packaging,
process identity checks and GDB integration. The original Plasma backend and
optional Windows 11 layout remain available.

## Build and run

On Debian 12 or later, Ubuntu 24.04 or Linux Mint 22, install the build
dependencies and run from the project root.

```sh
sudo apt install build-essential pkg-config qmake6 qt6-base-dev qt6-base-dev-tools qt6-l10n-tools libgl-dev libxcb1-dev
mkdir -p build
(cd build && qmake6 ../src && make -j"$(nproc)")
./build/taskmgr
```

For a desktop launcher and a package managed by APT, build the Debian package.

```sh
sudo apt install debhelper dpkg-dev
./packaging/package-deb.sh
sudo apt install ./packaging/output/tuxmanager7_*.deb
```

Run `taskmgr` as the logged-in user. You can bind Ctrl+Shift+Esc to that
command in desktop keyboard settings. Preferences live in
`~/.config/TuxManager7`. Press Ctrl+Shift+C to copy selected process IDs.

## Linux behavior

* Applications uses KWin on Plasma or XCB on X11. Native Wayland sessions
  outside Plasma lack a general window-control interface. XWayland can only
  see its own clients. Go To Process needs a reported PID. On X11, windows
  supporting the ping protocol show **Not Responding** after five seconds
  without a reply. End Task asks the window manager to close the window.
* End Process and End Process Tree confirm the selection, send SIGTERM, then
  send SIGKILL through the same Linux process descriptors after three seconds
  if the manager is still running. The tree is a snapshot of descendants.
  Priority classes map to nice values, including -20 for Realtime.
* Debug and Create Dump File use the optional `gdb` package. Debug also
  requires a terminal emulator. The kernel may deny attachment. Dumps can
  contain sensitive memory and are saved in a private temporary directory.
  UAC virtualization has no Linux equivalent.
* Services uses systemd and the desktop authorization policy. Users uses
  logind. Disconnect requests a session lock, Logoff can end the session,
  and Send Message uses desktop notifications for the current account.
* Hardware and kernel counters follow Linux semantics. The desktop controls
  fonts, scaling and frame decorations. The [reference notes](docs/windows7.md)
  describe the Windows layout. [Guest tests](tests/README.md) cover risky actions
  in a disposable QEMU VM.

## Screenshots

These screenshots show the upstream Win7Nux layout. Fonts and controls vary by desktop.

| Applications | Processes | Services |
| --- | --- | --- |
| <img src="screenshots/win7/applications.png" alt="Applications tab" width="270"> | <img src="screenshots/win7/processes.png" alt="Processes tab" width="270"> | <img src="screenshots/win7/services.png" alt="Services tab" width="270"> |
| **Performance** | **Networking** | **Users** |
| <img src="screenshots/win7/performance.png" alt="Performance tab" width="270"> | <img src="screenshots/win7/networking.png" alt="Networking tab" width="270"> | <img src="screenshots/win7/users.png" alt="Users tab" width="270"> |

The Windows 11 layout, and the Windows 7 layout in the dark theme:

| Processes | Performance |
| --- | --- |
| <img src="screenshots/win11/processes-dark.png" alt="Processes page, Windows 11 layout, dark" width="410"> | <img src="screenshots/win11/performance-dark.png" alt="Performance page, Windows 11 layout, dark" width="410"> |
| **App history** | **Details** |
| <img src="screenshots/win11/app-history-dark.png" alt="App history page, Windows 11 layout, dark" width="410"> | <img src="screenshots/win11/details-light.png" alt="Details page, Windows 11 layout, light" width="410"> |

<img src="screenshots/win7/processes-dark.png" alt="Processes tab, Windows 7 layout, dark" width="270">

## What it does

- **Applications:** the open windows, with End Task, Switch To and New Task...
  and the Windows menu (tile, cascade, minimize, maximize, bring to front).
  Go To Process jumps to the window's process.
- **Processes:** Image Name, User Name, CPU, Memory (Private Working Set) and
  Description, Select Columns..., End Process, End Process Tree, Set Priority,
  Set Affinity..., Open File Location, Debug, Create Dump File, Properties and Go to Service(s).
- **Services:** the systemd services, with Go to Process; Services... opens
  the full service list.
- **Performance:** CPU and memory meters and history graphs, one graph per
  CPU, kernel times, and the Physical Memory, Kernel Memory and System
  figures. Resource Monitor... opens the full Tux Manager performance view
  (disks, network, GPU, swap).
- **Networking:** a graph and a row per network adapter.
- **Users:** the logged-in users and their sessions.
- **Options:** Always On Top, Minimize On Use, Hide When Minimized, and Update
  Speed High, Normal, Low or Paused. Ctrl+Shift+Esc opens it on Win7Nux.
- **Windows 11 layout** (View > Windows 11 Layout, or Ctrl+Shift+L): the pages
  of the Windows 11 Task Manager, placed as Windows 11 places them, with the
  search box, the navigation pane and the command bar. Processes groups apps
  and their processes with a heat map; Performance shows CPU, memory, every
  disk, adapter and GPU; Users lists the signed-in users with their
  processes; App history, Startup apps (the desktop's autostart entries),
  Details, Services and Settings follow.
- **Dark theme** (View > App Theme: Light, Dark or Use System Setting): for
  both layouts. Under Kvantum, the desktop's own Kvantum theme is turned dark
  on your machine the first time; nothing of it is shipped here.

## Credits

[BuggingDev](https://github.com/BuggingDev/TuxManager7) built the Windows 7
and Windows 11 layouts for [Win7Nux](https://github.com/BuggingDev/Win7Nux).
Petr Bena and the [Tux Manager contributors](https://github.com/benapetr/TuxManager)
built the underlying system monitor.

## License

GPL-3.0-or-later, the same as Tux Manager. See [LICENSE](LICENSE).

# The Windows 7 look: sources and measurements

TuxManager7 copies the Windows 7 Task Manager (taskmgr 6.1, English UI).
Every text, default and layout value below comes from a source listed at the
end of this page, or was measured on the reference screenshots listed there.
Choices that have no source are listed in their own section, so they can be
corrected when a source turns up.

No Windows file, icon, font or screenshot is part of this repository. The
screenshots in the README are of TuxManager7 itself.

## Window, menus and options

- Window title "Windows Task Manager" [LAB][KB].
- Menu bar File, Options, View, Windows, Help. The Windows menu is shown on the
  Applications tab only [F1–F6][RA].
- File: New Task (Run...), separator, Exit Task Manager [KB][WRC].
- Options: Always On Top (on), Minimize On Use (on), Hide When Minimized (off)
  [BG]. Minimize On Use minimizes Task Manager after Switch To [BI]. Hide When
  Minimized leaves only the CPU icon in the notification area [M2]. The Users
  tab adds Show Full Account Name and the Networking tab adds Tab Always Active
  [TR2].
- View: Refresh Now and Update Speed (High, Normal, Low, Paused) [RA]. High is
  twice a second and Low every 4 seconds [GI][RA][IO]. F5 refreshes while
  paused [GI]. Normal is disputed, see the last section.
- View, per tab:
  - Applications: Large Icons, Small Icons, Details (default) [TL].
  - Processes: Select Columns... [M1].
  - Performance: CPU History (One Graph, All CPUs / One Graph Per CPU)
    [MW][QC][WRC] and Show Kernel Times [TR2].
  - Networking: Select Columns [WP] and Network Adapter History (Bytes Sent,
    Bytes Received, Bytes Total) [TR2][TL][ED][ET].
  - Users: Select Columns [GI].
- Windows: Tile Horizontally, Tile Vertically, Minimize, Maximize, Cascade,
  Bring To Front, in the order of the Windows resource file [WRC][RA][XW].
- Help: Task Manager Help Topics and About Task Manager [KB2][NV][WP11].
- Notification area menu: Restore, Close, separator, Always on Top [WRC].
- Double-clicking the empty part of the window hides or shows the menu bar,
  tabs and status bar [M2].
- One Task Manager at a time: starting it again (Ctrl+Shift+Esc, the taskbar
  menu) shows the running one; a new one starts only if the running one does
  not answer [SU980][ROS].

## Tabs

- Order: Applications, Processes, Services, Performance, Networking, Users
  [TN][WA]. Applications is shown first [TR1].
- Applications: columns Task and Status ("Running") [WP][F1]; buttons End
  Task [M4], Switch To and New Task... [LAB][F1]. Task Manager does not list
  its own window [F1].
- Applications menu on a task: Switch To, Bring To Front, Minimize, Maximize,
  End Task, Create Dump File, Go To Process [ITE][VO]. Tile and Cascade apply
  to several selected tasks [VO]. This fork uses GDB to create an ELF core file.
- Processes: default columns Image Name, User Name, CPU, Memory (Private
  Working Set), Description [BC][LAB][F2], sorted by Image Name. Buttons "Show
  processes from all users" with the UAC shield [M1][F2] and End Process [M3].
- Process menu: Open File Location, End Process, End Process Tree, Debug, UAC
  Virtualization, Create Dump File, Set Priority, Set Affinity..., Properties,
  Go to Service(s) [DE][OS][MSQ3]. Priorities Realtime, High, AboveNormal,
  Normal, BelowNormal, Low [SY][TRP]. This fork offers Debug and Create Dump File via GDB.
  UAC virtualization has no Linux counterpart.
- Select Columns dialog: title "Select Process Page Columns" [LAB][SH][DL],
  text "Select the columns that will appear on the Process page of the Task
  Manager." [NV][WPO].
- Services: columns Name, PID, Description, Status, Group [F3]; button
  Services... with the shield [BC][F3]; Go to Process on a service [SH].
- Performance: boxes CPU Usage, CPU Usage History, Memory, Physical Memory
  Usage History [BC][AP]. Physical Memory (MB): Total, Cached, Available,
  Free. Kernel Memory (MB): Paged, Nonpaged. System: Handles, Threads,
  Processes, Up Time, Commit (MB) [SH][W7U][I1]. Button Resource Monitor...
  [SH][I1].
- Networking: one graph per adapter, titled with its name [DA][F5]. The graph
  plots utilization in percent of the link speed [QN] and rescales by itself
  [SU2]. Scale labels such as "1 %", "0.50 %", "0 %" [F5]. Columns Adapter
  Name, Network Utilization, Link Speed, State [WP][F5]. Bytes Sent is red,
  Bytes Received yellow and Bytes Total green; Total is on by default
  [TRN][ET][JH].
- Users: columns User, ID, Status, Client Name, Session [F6][GI]; buttons
  Disconnect, Logoff, Send Message... [F6][LAB].
- Status bar: "Processes: N", "CPU Usage: N%", "Physical Memory: N%" [I1][BC].

## Dialogs

- End Process: "Do you want to end %s?", then "If an open program is
  associated with this process, it will close and you will lose any unsaved
  data. If you end a system process, it might result in system instability.
  Are you sure you want to continue?", button "End process" [WDC][PHY][MSQ1].
- End Process Tree: "Do you want to end the process tree of %s?", then "If
  open programs or processes are associated with this process tree, they will
  close and you will lose any unsaved data. If you end a system process, it
  might result in system instability. Are you sure you want to continue?",
  button "End process tree" [WDC][BD].
- Errors: "Unable to Terminate Process" [WRC][RW], "Unable to Change Priority"
  [WRC][TC][JA] and "Unable to Access or Set Process Affinity" [WRC][SC], each
  with "The operation could not be completed." and "Access is denied."
  [RW][JA][SC].
- Affinity: title "Processor Affinity", text "Which processors are allowed to
  run name?" [PCP][GOG], entries "<All Processors>" [CH] and one per CPU.
  "Invalid Option" and "The process must have affinity with at least one
  processor" [WRC].

## Graph colours and sizes (measured on [I1] and [F4])

- Background #000000; grid #008040, 1 px lines every 12 px.
- CPU line #00FF00, kernel line #FF0000 [TR2][WP], memory history line
  #0080FF.
- Meters: two columns of LED bars at a 3 px pitch, lit #00FF00, unlit
  #008000, text #00FF00.
- Networking: scale labels and axis #FFFF00; horizontal lines every 1/7 of the
  graph height, counted from the bottom.
- 2 px per sample, 2 px pen.

## Layout (measured on [F1]–[F6], 412×459 px windows)

- Client area about 396×421 px. The tab control sits 5 px inside the client
  area. Tab and page border #898C95.
- List pages (Applications, Processes, Services, Users): the list starts 17 px
  from the left page border, 16 px from the top and 13 px from the right.
  Buttons are 76×21 px, 8 px apart, 7 px below the list and 15 px above the
  bottom border.
- List header 24 px high. Unsorted section: white top, then #F7F8FA to
  #F1F2F4, bottom line #D5D5D5. Sorted section: white top line, then #F2F9FC,
  then #E1F1F9 to #D8ECF6, border #96D9F9 on the left, right and bottom. Sort
  arrow 7×4 px at the top centre, pointing up when ascending. Labels start
  5–7 px into the column, left aligned, cut with "...".
- List body: a vertical line #EBF4FE at the right edge of every column, no
  horizontal lines; rows 17 px.
- Column widths in px, which fill the list less the width of a scroll bar:
  Processes 91/64/33/70/74, Services 80/40/80/52/80, Users 81/35/60/78/78,
  Applications 272/60, Networking 100/96/60/90.
- Status bar: top line #919191, then a white line, background #F1EDED; panes
  103 and 130 px, separated by 1 px #D7D7D7 lines; size grip on the right.
- Performance: boxes 15 px from the left page border, 13 px from the right,
  12 px from the top and 15 px from the bottom. CPU Usage box 90 px wide, 15 px
  from the history box; meter 9 px inside its box. The figures form two equal
  columns 13 px apart; Kernel Memory sits under Physical Memory; Resource
  Monitor... spans the right column, 16 px under System.
- Networking: margins 9, 13, 7 and 2 px; 7 px between the graph box and the
  table; the graph is 6 px inside its box on the left and 7 px on the right.
- Font: Segoe UI 9 pt, a 16 px line at 96 dpi ((2210 + 514) / 2048 em of
  12 px; Selawik shares these metrics [SW]). TuxManager7 scales every value
  above by the height of the system font divided by 16.

## The Windows 11 layout

TuxManager7 can also take the layout of the Windows 11 Task Manager (version
22H2 and later) and keep the Windows 7 theme: View > Windows 11 Layout, the
button at the top right, or Ctrl+Shift+L. The button on the other side goes
back, and the choice is kept. Positions and sizes come from [TM11], measured
to the pixel on a 1530×870 px window.

- Pages: Processes, Performance, App history, Startup apps, Users, Details,
  Services, with Settings at the bottom of the navigation pane
  [B22557][TM11]. The pane folds to its icons when the window is narrower
  than 1008 px, as a WinUI navigation view does [NVW].
- The search box above the pages filters the list of the page shown
  [TM11][WAS].
- Command bars [TM11]. Every page but Settings starts with Run new task
  [B22557]:
  - Processes: Run new task | End task, Efficiency mode, More.
  - Performance and App history: Run new task | More.
  - Startup apps: Run new task | Enable, Disable, Properties, More.
  - Users: Run new task | Disconnect, Manage user accounts | More.
  - Details: Run new task | End task, More.
  - Services: Run new task | Start, Stop, Restart | Open services, More.
- Processes: columns Name, Status, CPU, Memory, Disk, with the totals of the
  machine above the names [W8][TM11]. Cells are shaded by use and a critical
  total turns red [W8]. Efficiency mode sets the process to low priority
  [EFF] and shows a leaf in Status; a stopped process shows a pause sign
  [B22557].
- Performance: CPU, Memory, the disks, the network adapters and the GPUs, in
  that order, each with its graph in the list on the left [TM11]. The graphs
  hold 60 seconds and the grid moves with them. Line and fill colours in the
  dark theme are measured: CPU #39B8E3, Memory #5C9EFA, Disk #84C718,
  network #F5628E, GPU #DE68F2 [TM11]. Ctrl+C or More > Copy copies the part
  shown as text.
- App history: the caption, the "Delete usage history" link, the 27 px list
  header and "No data" under an empty list are placed as in [TM11].
- Startup apps: "Last BIOS time" at the top right [TM11]. Here it is the time
  the firmware took before the boot loader, as systemd measures it
  (`systemd-analyze` "firmware") [SDA]. Without UEFI timings it is not shown.
  "Not measured" is what Windows shows for an app whose startup has not been
  timed [TWC].
  Enable **Measure startup impact at sign-in** on the Startup apps page to
  collect CPU time and block I/O from systemd user autostart services on
  cgroup v2. The sampler runs once a second for 15 seconds, then exits.
  Hover over an impact rating for the last measurement and timestamp.
  High means over 1 second of CPU time or over 3 MiB of I/O. Medium starts
  at 300 ms or 300 KiB. When I/O is unavailable the rating uses CPU alone.
  Services that exit before sampling or run outside the user app slice may
  stay unmeasured. Disabling collection removes the sampler's autostart
  entry and keeps the last report in `$XDG_CACHE_HOME/taskmgr/startup.json`.
- Users: one row per signed-in user, with the user's picture and the user's
  apps and processes under it [TM11]. The picture is the AccountsService icon
  or `~/.face`.
- Details: columns Name, PID, Status, User name, CPU, Memory (active private
  working set), Description, in 25 px rows with a 25 px header [TM11]. The
  plain lists of Details and Services draw a two-pixel line at the right of
  each column: #3B3B3B and #17202A in the dark theme [TM11].
- Services: columns Name 180, PID 48, Description 500, Status 100, Group
  100 px [TM11].
- Lists stop their column lines at the last row [TM11].

## Dark theme

- View > App Theme and the App theme card of Settings: Light, Dark, Use
  System Setting, the names of Windows 11 Task Manager's App theme list
  [TM11]. Use System Setting follows the desktop's colour scheme.
- Windows 7 had no dark theme. What the Windows 11 layout paints itself
  takes the colours of Windows 11 Task Manager's dark theme [TM11].
- The Windows 7 theme is made dark on the user's machine. Under Kvantum,
  TuxManager7 writes a dark copy of the desktop's Kvantum theme to
  `~/.config/Kvantum/<theme>Dark` the first time and loads it with Kvantum's
  "kvantum-dark" style. Every colour of the theme, the pictures inside its
  SVG included, is changed in OKLab [OKL]:
  - greys turn over: a lightness L becomes 0.24 + 0.70 × (1 − L);
  - strong colours keep their lightness;
  - pale tints turn dark like greys and keep their hue.
- No part of the theme is in this repository. Other styles get Fusion with a
  dark palette.

## Choices without a source

- Update Speed Normal: every 2 seconds per [GI], [RA] and a Windows 7 user in
  [QN]; every second per [IO] and the Microsoft answer in [QN]. TuxManager7
  uses 1 second.
- The graph grid scrolls with the samples. The grid offset differs between
  reference captures, which fits a scrolling grid, but no text says so.
- The descending sort arrow is the ascending one flipped.
- The Task column takes the extra width when the window grows.
- A sorted header section keeps the theme's look while hovered or pressed.
- The page content starts 4 px inside the page border, which is the frame of
  the Kvantum theme of Win7Nux; the margins above are measured from the
  border.
- The window is as wide as the tab row needs and keeps the 421:396 shape of
  the Windows 7 window.
- The Select Columns dialogs of the Networking and Users tabs use "Select
  Columns" and "Select the columns that will appear in the table.".
- The keyboard menu (Menu key, Shift+F10) opens at the selected row.
- The separators of the process menu split it into the groups listed above.
- Applications and Networking are sorted by name, as on the reference
  screenshots; clicking a header reverses the order.

Windows 11 layout:

- The typeface is Windows 11's Segoe UI Variable when it is installed (it is
  not shipped: copy SegUIVar.ttf from a Windows of your own). Task Manager
  draws every size at its Text optical size, 10.5: the word positions of
  12 px rows and the 14 px search prompt, and the width and ink of the 28 px
  Performance heading, fit 10.5 within half a pixel, where an optical size
  that follows the size (9 at 12 px, 21 or 28 at 28 px) is 2 to 3 px off;
  the heading is Regular. Without it the typeface is Noto Sans, which reads
  well on Linux at these sizes and comes with KDE Plasma; its semibold is
  Noto Sans Medium, which is as dark at 12 px.
- Glyphs of Segoe Fluent Icons (also not shipped) get Windows 11's gray
  antialiasing: DirectWrite lays more ink on the pixels an edge crosses than
  FreeType, so the coverage is raised through a table fitted to the same
  glyphs on Windows 11 screenshots (Qt's coverage 0.05 becomes 0.07, 0.25
  becomes 0.50, 0.5 becomes 0.75).
- The search prompt is upright in the dark theme, as Windows 11's, and in
  italics in the light theme, as Windows 7's.
- What the More menus hold: [TM11] shows only the buttons. Processes and
  Users: Group by type, Expand all, Collapse all. Performance: Copy and Open
  Resource Monitor. App history: Delete usage history. Startup apps: Open
  file location. Details and Services: their context menu.
- Copy writes the title, the model, the facts and the figures, one per line,
  the values after a tab.
- Processes samples accessible TCP sockets with iproute2's ss and GPU
  engine times from DRM fdinfo. Rates require two samples of the same
  PID, start time and counter. A dash means no comparable samples.
  TCP covers acknowledged and received bytes on unshared sockets. UDP and
  connections that close between samples are omitted. GPU shows the busiest
  observed engine of a DRM client. Neither column measures system totals.
- Heat map: the shades between Windows' pale yellow and orange [W8], the
  bright blue and the red of the dark theme, and red from 90 %. Disk cells
  are full at 100 MB/s. In App history the shades are relative to the app
  that used the most.
- Group headings look like those of Windows 7 Explorer [EXD], with the title
  over the icons of the rows; #99CCFF is their dark title colour.
- Light colours of the Windows 11 layout's own lines: the column lines of the
  plain lists (#E3E8EE and #F3F8FE) and their header dividers (#D5D5D5).
- Performance in the light theme uses the graph colours of Windows 10's Task
  Manager.
- Performance on Linux:
  - Memory: In use is total less available; Compressed is zram or zswap;
    Committed is Committed_AS of RAM plus swap; Cached is Cached + Buffers +
    SReclaimable − Shmem; Paged pool is SReclaimable; Non-paged pool is
    SUnreclaim + KernelStack + PageTables. In the composition bar, Modified
    is Dirty + Writeback and Standby is available less free.
  - CPU: Handles are the open files of `/proc/sys/fs/file-nr`.
    Virtualization is Enabled with `/dev/kvm`, Disabled with only the vmx or
    svm flag, and Not capable without them. Inside a virtual machine the
    line is "Virtual machine: Yes", as in Windows.
- App history sums observed CPU time and disk bytes for the current user's
  recognized apps on the Processes, Users and App history pages. Apps that
  exit between snapshots may be missed. Daily totals in local QSettings
  survive restarts for 30 days by default. Select session only, 1, 7, 30
  or 90 days. Delete usage history clears the totals after confirmation.
- Users: Disconnect locks the user's sessions (`loginctl lock-session`).
  Manage user accounts opens the Users page of KDE System Settings or of
  GNOME Settings.
- Details: Status is Running, or Suspended for a stopped process. The widths
  of Status (100), Memory (170) and Description (500) are not in [TM11].

## Sources

Microsoft and archived Microsoft pages:

- M1 https://web.archive.org/web/20130126001701/http://windows.microsoft.com/en-US/windows7/What-do-the-Task-Manager-memory-columns-mean
- M2 https://web.archive.org/web/20130225144551/http://windows.microsoft.com/en-US/windows7/Using-Task-Manager-frequently-asked-questions
- M3 https://web.archive.org/web/20121114091639/http://windows.microsoft.com/en-US/windows7/End-a-process
- M4 https://web.archive.org/web/20130118002606/http://windows.microsoft.com/en-US/windows7/Exit-a-program-that-isnt-responding
- KB https://learn.microsoft.com/en-us/troubleshoot/windows-client/performance/running-exe-starts-another-program
- KB2 https://mskb.pkisolutions.com/kb/323527 (Microsoft KB 323527, mirror)
- QC https://learn.microsoft.com/en-us/answers/a/2948749
- QN https://learn.microsoft.com/en-us/answers/questions/2497895/task-manager-network-what-is-it-actually-telling-y
- MSQ1 https://learn.microsoft.com/en-us/answers/questions/2568268/icon-removing-from-windows-7-notification-area
- MSQ3 https://learn.microsoft.com/en-us/answers/questions/2535460/abnormally-high-cpu-usage-from-svchost-exe-solved
- AP https://techcommunity.microsoft.com/blog/askperf/finally-a-windows-task-manager-performance-tab-blog/375332
- JH https://learn.microsoft.com/en-us/archive/blogs/jhoward/task-manager-additional-network-information
- SW https://github.com/microsoft/Selawik

Resource files and string tables:

- WRC https://gitlab.winehq.org/wine/wine/-/raw/master/programs/taskmgr/taskmgr.rc
- WP11 https://www.winehq.org/pipermail/wine-patches/2011-April/100878.html
- WPO https://git.qvq.network/mirrors/wine/-/blob/wine-5.0.3/po/en_US.po?ref_type=tags
- WDC https://windows10dll.nirsoft.net/wdc_dll.html
- NV https://m.blog.naver.com/dnhcom/220435935344 (Microsoft English–Korean Task Manager glossary)

Guides, labs and books:

- LAB https://itexamanswers.net/6-1-1-5-lab-task-manager-in-windows-7-and-vista-answers.html
- ITE https://itexamanswers.net/11-1-3-4-lab-work-with-task-manager-instruction-answers-ite-v7-0.html
- DL https://www.dell.com/support/kbdoc/en-ag/000139671/how-to-use-task-manager-in-windows-7-on-your-dell-pc
- SH https://web.archive.org/web/20111225131402/http://www.techrepublic.com/blog/window-on-windows/reap-the-benefits-of-windows-7s-task-manager/2576
- TR1 https://web.archive.org/web/20101231203740/http://www.techradar.com/news/computing/pc/15-task-manager-tips-for-a-faster-pc-649623
- TR2 https://web.archive.org/web/20121117182245/http://www.techradar.com/news/computing/pc/15-task-manager-tips-for-a-faster-pc-649623/2
- W7U https://cdn.ttgtmedia.com/searchSystemsChannel/downloads/Tuning_Windows_7s_performance_CH06.pdf
- GI https://www.giac.org/paper/gcfa/3009/name-uncover-meaning-windows-files-processes/115232
- TN https://windows.tips.net/T012208_Understanding_the_Task_Manager.html
- WA https://winaero.com/get-classic-old-task-manager-in-windows-10/
- TL https://techlogon.com/how-to-customize-windows-task-manager-and-change-its-colors/
- RA https://rasekhoon.net/article/show/169426
- WP https://en.wikipedia.org/w/index.php?title=Windows_Task_Manager&oldid=471713485
- BC https://www.bleepingcomputer.com/tutorials/how-to-use-the-windows-task-manager/
- BG https://blog.bitsofgenius.com/?p=487
- XW http://xpwasmyidea.blogspot.com/2011/10/how-microsoft-broke-task-manager-in.html
- DA https://voyager.deanza.edu/~hso/cis170f/lecture/ch10/win04/other.html
- VO https://voer.edu.vn/m/windows-task-manager/f62bfe14
- IO https://tutorial.wmlcloud.com/windows_7/Monitoring-Performance-in-Real-Time-(part-1)---Using-Windows-Task-Manager.aspx (Windows 7 Inside Out; offline, seen in a search snippet)
- BI https://guides.wmlcloud.com/technology/windows-7---managing-programs-and-processes---getting-to-know-task-manager,-choosing-task-manager-views.aspx (Windows 7 Bible; offline, seen in a search snippet)

Forums and articles:

- MW https://www.mathworks.com/matlabcentral/answers/45127-home-pc-or-workstation-for-matlab
- SU2 https://superuser.com/questions/504408
- SU980 https://superuser.com/questions/980662/open-multiple-instances-of-taskmanager
- ROS https://reactos.org/archives/public/ros-dev/2009-February/011145.html
- ED https://edracing.com/edr/Data-usage.php
- ET https://www.elitetrader.com/et/threads/broadband-speed-upgrade-question.205587/
- TRN https://www.techrepublic.com/forums/discussions/how-does-a-web-page-consume-resources/
- TRP https://www.techrepublic.com/forums/discussions/start-program-with-realtime-priority-by-default/
- SY https://www.syschat.com/how-to-set-the-processes-priority-2380.html
- PHY https://phy25.com/blog/archives/bf-calls-office-and-browser.html
- BD https://www.blogsdna.com/36493/fix-swtor-this-application-has-encountered-an-unspecified-error.htm
- TC https://techcult.com/fix-unable-to-change-process-priority-in-task-manager/
- JA https://www.justanswer.com/computer/52fkn-hello-quite-visually-impaired-use-windows.html
- RW https://raywoodcockslatest.wordpress.com/2016/03/20/unable-to-terminate/
- SC https://steamcommunity.com/app/418460/discussions/1/1694914735990039356/
- PCP https://pcpartpicker.com/forums/topic/360436-how-can-i-choose-which-cores-for-programs-to-utilize
- GOG https://www.gog.com/forum/call_of_juarez/call_of_juarez_gunslinger_black_borders_and_stuttering
- DE https://talk.dengine.net/discussion/1232/doomsday-engine-menu-will-not-open
- OS https://oangsun.blogspot.com/2018/09/solusi-action-can-be-completed-because.html
- CH https://forums.chaos.com/t/processor-affinity-with-3-40/59397

Reference screenshots (measured, not copied):

- I1 https://upload.wikimedia.org/wikipedia/en/8/81/Win7-tskman-perf.png
- F1 https://images.tips.net/S15/Figs/T12208F1.png (Applications)
- F2 https://images.tips.net/S15/Figs/T12208F2.png (Processes)
- F3 https://images.tips.net/S15/Figs/T12208F3.png (Services)
- F4 https://images.tips.net/S15/Figs/T12208F4.png (Performance)
- F5 https://images.tips.net/S15/Figs/T12208F5.png (Networking)
- F6 https://images.tips.net/S15/Figs/T12208F6.png (Users)

KDE sources used for the window commands (KWin 6.8 scripting):

- https://invent.kde.org/plasma/kwin/-/raw/Plasma/6.8/src/window.h
- https://invent.kde.org/plasma/kwin/-/raw/Plasma/6.8/src/scripting/workspace_wrapper.h

Windows 11 layout and dark theme:

- TM11 Windows 11 Task Manager, every page in the dark theme, measured on
  1530×870 px screenshots of the maintainer's own copy. They show the
  maintainer's processes, so they are not published.
- B22557 https://blogs.windows.com/windows-insider/2022/02/16/announcing-windows-11-insider-preview-build-22557/
- W8 https://blogs.windows.com/windowsexperience/2013/06/06/windows-8-task-manager-in-depth/
- EFF https://devblogs.microsoft.com/performance-diagnostics/reduce-process-interference-with-task-manager-efficiency-mode/
- TWC https://www.thewindowsclub.com/startup-impact-not-measured-in-task-manager
- WAS https://winaero.com/how-to-enable-search-box-in-task-manager-on-windows-11/
- NVW https://learn.microsoft.com/en-us/windows/apps/design/controls/navigationview
- UXF https://learn.microsoft.com/en-us/windows/win32/uxguide/vis-fonts
- W7C Windows 7's default system colours, `HKEY_CURRENT_USER\Control Panel\Colors`:
  ButtonFace 240 240 240, Window 255 255 255, Hilight 51 153 255, GrayText
  109 109 109, HotTrackingColor 0 102 204. Seen in search snippets of
  https://www.edugeek.net/forums/topic/145684-high-contrast-stuck-in-username-and-password-boxes/
  (a Windows 7 forum) and https://superuser.com/questions/580982; both sites
  refuse automated reads.
- HB https://images.hanselman.com/blog/WindowsLiveWriter/GettingtoknowWindows7asaRemoteWorkerBitL_12D1D/3_4.png (Windows 7 Explorer, measured)
- EXD https://i.stack.imgur.com/Fxmus.png (Windows 7 Computer window with
  group headings, measured; also the [FX] source of the linux-explorer fork)
- SDA https://github.com/systemd/systemd/blob/main/src/analyze/analyze-time-data.c
  (the firmware time is FirmwareTimestampMonotonic less
  LoaderTimestampMonotonic) and
  https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.systemd1.html
- OKL https://bottosson.github.io/posts/oklab/ (Björn Ottosson, OKLab)

#!/bin/bash
# Only for a fresh, offline QEMU snapshot with the test ISO mounted at /mnt.
set -euo pipefail
[[ $(systemd-detect-virt) == kvm && $EUID == 0 ]]
[[ $(findmnt -no SOURCE /mnt) == /dev/sr0 && -e /mnt/guest-check ]]
[[ -f /etc/systemd/system/taskmgr-check.service && ! -e /run/taskmgr-disposable ]]
touch /run/taskmgr-disposable
hostnamectl set-hostname vmcheck
export XAUTHLOCALHOSTNAME=vmcheck
dpkg -i /mnt/tuxmanager7*.deb
desktop-file-validate /usr/share/applications/taskmgr.desktop
taskmgr --version
install -m 755 /mnt/guest-check /usr/local/bin/
cd /home/tester
result=0
runuser -u tester -- env PATH=/usr/local/bin:$PATH XDG_SESSION_TYPE=x11 LIBGL_ALWAYS_SOFTWARE=1 XDG_CURRENT_DESKTOP=X-Cinnamon \
    xvfb-run -a -s '-screen 0 1366x768x24' dbus-run-session -- bash -eu -c '
    cinnamon --replace >/tmp/cinnamon.log 2>&1 &
    for i in {1..40}; do wmctrl -m 2>/dev/null | grep -Ei "muffin|cinnamon" && break; sleep .5; done
    wmctrl -m
    sleep 2
    taskmgr >/tmp/taskmgr.log 2>&1 &
    app=$!
    sleep 2
    wmctrl -lp | grep "Windows Task Manager"
    xdotool search --onlyvisible --pid "$app" --name "Windows Task Manager" windowactivate --sync
    xdotool key alt+F4
    wait "$app"
    /usr/local/bin/guest-check
' || result=1

cat > /run/systemd/system/taskmgr-fixture.service <<'EOF'
[Service]
ExecStart=/bin/sleep 150
EOF
systemctl daemon-reload
systemd-run --unit=taskmgr-login -p PAMName=login --uid=tester -E XDG_SESSION_CLASS=user -E XDG_SESSION_TYPE=tty /bin/sleep 120
sleep 1
loginctl list-sessions
export TEST_SESSION=$(loginctl list-sessions --no-legend | awk '$3=="tester" {print $1;exit}')
dbus-monitor --system "type='signal',interface='org.freedesktop.login1.Session',member='Lock'" > /tmp/lock.log 2>&1 &
xvfb-run -a /usr/local/bin/guest-check || result=1
grep 'member=Lock' /tmp/lock.log || result=1
if (( result == 0 )); then echo GUEST_ACTIONS_PASS; else echo GUEST_ACTIONS_FAILED; exit 1; fi

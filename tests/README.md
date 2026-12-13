# QEMU integration checks

These tests manipulate real windows, priorities, affinity, processes, services
and sessions. Use a disposable **Debian 12 QEMU/KVM guest** with no shared
folders or host disks. The guest runs the test script from its virtual CD
as root and powers off when the script exits. Only use a test ISO you built
and reviewed. Never enable the guest service on your workstation.

## Prepare the guest once

Start with a clean Debian 12 amd64 systemd installation and at least two
virtual CPUs. Inside that VM, as root, install the dependencies and create
a dedicated test user.

```sh
apt install --no-install-recommends cinnamon cinnamon-session cinnamon-settings-daemon muffin \
    xvfb xauth xterm xdotool wmctrl x11-utils xfonts-base dbus-x11 dbus-user-session \
    libgl1-mesa-dri fonts-dejavu-core gdb desktop-file-utils libqt6test6 libqt6svg6 \
    libqt6widgets6 libqt6dbus6 qt6-qpa-plugins
useradd -m -s /bin/bash tester
```

Copy `tests/taskmgr-check.service` to `/etc/systemd/system/` in the guest.
Enable it for the next boot with `systemctl enable taskmgr-check.service`.
Mask the guest's serial login prompt with
`systemctl mask serial-getty@ttyS0.service` so it cannot interrupt test logs.
Shut down the VM and keep the base disk read-only.

## Build and run

Use a clean out-of-tree build from the main README, the matching Debian
package and the same or an older runtime ABI than the guest. The test harness
links the application's own objects and requires Qt Test. Install
`genisoimage` and `qemu-system-x86` on the build machine.

```sh
./tests/build-guest.sh
genisoimage -quiet -o build/actions.iso -R -J -graft-points \
    test.sh=tests/guest.sh guest-check=build/guest-check packaging/output/tuxmanager7_*.deb
qemu-system-x86_64 -enable-kvm -cpu host -smp 4 -m 4096 -snapshot -nic none \
    -drive file=/path/to/debian.qcow2,format=qcow2,if=virtio \
    -display none -serial stdio -no-reboot -cdrom build/actions.iso
```

Look for `GUEST_ACTIONS_PASS` on the serial console. A successful boot or
clean shutdown alone does not imply success.

The desktop pass launches the installed package, then exercises the
Applications tab as an ordinary user under Cinnamon on Xvfb. A separate
privileged pass operates on test processes, a transient service and a
disposable logind session. It verifies the Lock signal independently
of a particular lock screen. The tests do not require a Windows image.

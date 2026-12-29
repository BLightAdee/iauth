#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Build (optional) and deploy dev.idroid.ext.appleauth (iphoneos-arm64 rootless)
# to a Pixel 8 running HAKIOS-Pixel8 over Wi-Fi SSH or USB usbmux.
#
# Usage:
#   HAKIOS_HOST=192.168.0.107 ./deploy-hakios.sh [--build] [--restart-daemons]
#   HAKIOS_USB_PROXY=/path/to/usbmux-ssh.py ./deploy-hakios.sh [--build] [--restart-daemons]
set -eu

DIR="$(cd "$(dirname "$0")" && pwd)"
DO_BUILD=0
DO_RESTART=0

for arg in "$@"; do
  case "$arg" in
    --build) DO_BUILD=1 ;;
    --restart-daemons) DO_RESTART=1 ;;
    -h|--help)
      sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
      exit 0
      ;;
    *)
      echo "error: unknown option: $arg" >&2
      exit 1
      ;;
  esac
done

if [ "$DO_BUILD" -eq 1 ]; then
  IOS_MIN_VER="${IOS_MIN_VER:-26.0}" "$DIR/build.sh"
fi

VERSION="$(sed -n 's/^Version:[[:space:]]*//p' "$DIR/DEBIAN/control" | head -n1)"
DEB="$DIR/out/dev.idroid.ext.appleauth_${VERSION}_iphoneos-arm64.deb"
if [ ! -f "$DEB" ]; then
  echo "error: package not found: $DEB (run ./build.sh or pass --build)" >&2
  exit 1
fi

SSH_KEY="${HAKIOS_SSH_KEY:-$HOME/Library/Application Support/HakiOS-Pixel8-Installer/phone/id_phone}"
if [ ! -f "$SSH_KEY" ]; then
  echo "error: SSH key not found: $SSH_KEY (set HAKIOS_SSH_KEY)" >&2
  exit 1
fi

if [ -n "${HAKIOS_HOST:-}" ]; then
  TARGET="root@${HAKIOS_HOST}"
  SSH_CMD="ssh -i \"$SSH_KEY\" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8 -o LogLevel=ERROR"
  run_ssh() {
    ssh -i "$SSH_KEY" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8 -o LogLevel=ERROR "$TARGET" "$@"
  }
elif [ -n "${HAKIOS_USB_PROXY:-}" ]; then
  TARGET="root@phone"
  run_ssh() {
    ssh -o ProxyCommand="$HAKIOS_USB_PROXY" -i "$SSH_KEY" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8 -o LogLevel=ERROR "$TARGET" "$@"
  }
else
  echo "error: set HAKIOS_HOST=<phone-ip> or HAKIOS_USB_PROXY=/path/to/usbmux-ssh.py" >&2
  exit 1
fi

echo "==> Uploading $(basename "$DEB") to $TARGET..."
run_ssh 'export PATH=/var/jb/usr/local/sbin:/var/jb/usr/local/bin:/var/jb/usr/sbin:/var/jb/usr/bin:/var/jb/sbin:/var/jb/bin:/usr/sbin:/usr/bin:/sbin:/bin; mkdir -p /var/jb/tmp && cat > /var/jb/tmp/appleauth.deb' < "$DEB"

echo "==> Installing via /var/jb/usr/bin/dpkg..."
run_ssh '
  set -e
  export PATH=/var/jb/usr/local/sbin:/var/jb/usr/local/bin:/var/jb/usr/sbin:/var/jb/usr/bin:/var/jb/sbin:/var/jb/bin:/usr/sbin:/usr/bin:/sbin:/bin
  dpkg -i /var/jb/tmp/appleauth.deb
  rm -f /var/jb/tmp/appleauth.deb
  dpkg -s dev.idroid.ext.appleauth | grep -E "^(Package|Status|Version|Architecture):"
  echo "kern.exec_tweaks=$(sysctl -n kern.exec_tweaks)"
  launchctl list | grep "dev\.idroid\.ext\." || true
'

if [ "$DO_RESTART" -eq 1 ]; then
  echo "==> Restarting target auth/store daemons so AuthCompat.dylib loads..."
  run_ssh '
    export PATH=/var/jb/usr/local/sbin:/var/jb/usr/local/bin:/var/jb/usr/sbin:/var/jb/usr/bin:/var/jb/sbin:/var/jb/bin:/usr/sbin:/usr/bin:/sbin:/bin
    for label in com.apple.akd com.apple.accountsd com.apple.appleaccountd com.apple.cdpd com.apple.mobileactivationd com.apple.appstored com.apple.itunesstored com.apple.amsaccountsd com.apple.storekitd com.apple.mobile.installd; do
      launchctl kickstart -k "system/$label" >/dev/null 2>&1 || true
    done
    sleep 1
    launchctl list | grep -E "dev\.idroid\.ext\.|com\.apple\.(akd|accountsd|appleaccountd|cdpd|mobileactivationd|appstored|itunesstored|amsaccountsd|storekitd|mobile\.installd)" || true
  '
fi
echo "==> Done (v$VERSION deployed to HAKIOS-Pixel8)."

#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Bootstrap the iauth LaunchDaemons on HAKIOS-Pixel8, where launchd does not
# auto-load /var/jb/Library/LaunchDaemons/*.plist at boot. Invoked by
# /var/jb/prep.sh on boot and by DEBIAN/postinst on install/upgrade.
set -eu

# Only act on HAKIOS (rootless /var/jb).
[ -d /hakios ] || exit 0

PATH=/var/jb/usr/local/sbin:/var/jb/usr/local/bin:/var/jb/usr/sbin:/var/jb/usr/bin:/var/jb/sbin:/var/jb/bin:/usr/sbin:/usr/bin:/sbin:/bin
export PATH

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
JBROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
LAUNCHCTL="$JBROOT/usr/bin/launchctl"
[ -x "$LAUNCHCTL" ] || exit 0

RELOAD=0
if [ "${1:-}" = "--reload" ]; then
  RELOAD=1
fi

mkdir -p "$JBROOT/tmp" "$JBROOT/var/db/idroid-auth"
chmod 1777 "$JBROOT/tmp" || true

for label in dev.idroid.ext.anisetted dev.idroid.ext.nacd dev.idroid.ext.fairplayd; do
  plist="$JBROOT/Library/LaunchDaemons/${label}.plist"
  [ -f "$plist" ] || continue
  if [ "$RELOAD" -eq 1 ]; then
    "$LAUNCHCTL" bootout "system/$label" >/dev/null 2>&1 || true
    # Brief wait so the old process releases its loopback port.
    sleep 1
  elif "$LAUNCHCTL" list "$label" >/dev/null 2>&1; then
    continue
  fi
  "$LAUNCHCTL" bootstrap system "$plist" >/dev/null 2>&1 || true
done

if [ -x /hakios/bin/tweakset ]; then
  /hakios/bin/tweakset >/dev/null 2>&1 || true
fi
exit 0

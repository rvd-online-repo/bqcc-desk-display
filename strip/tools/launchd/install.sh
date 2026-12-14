#!/bin/bash
# Install the two macOS LaunchAgents for the calendar chain (optional; see strip/README.md):
#   calexport: exports macOS Calendar events to strip/data/*.ics every 15 min
#   calserve:  serves those files to the unit over HTTPS (pinned key + secret token)
#   strip/tools/launchd/install.sh            install + start both
#   strip/tools/launchd/install.sh remove     stop + remove both
set -euo pipefail
REPO=$(cd "$(dirname "$0")/../../.." && pwd)
LA=~/Library/LaunchAgents
mkdir -p "$REPO/strip/data/calserve" && chmod 700 "$REPO/strip/data"
for n in calexport calserve; do
  launchctl bootout "gui/$(id -u)/local.deskstrip.$n" 2>/dev/null || true
  if [ "${1:-}" = remove ]; then rm -f "$LA/local.deskstrip.$n.plist"; continue; fi
  sed "s|__REPO__|$REPO|g" "$(dirname "$0")/local.deskstrip.$n.plist" > "$LA/local.deskstrip.$n.plist"
  launchctl bootstrap "gui/$(id -u)" "$LA/local.deskstrip.$n.plist"
done
echo "done"

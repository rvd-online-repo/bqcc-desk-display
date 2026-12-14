#!/bin/bash
# Re-export macOS Calendar → strip/data/*.ics. Run by the LaunchAgent
# local.deskstrip.calexport every 15 minutes (and at login).
# Goes through `open` so CalExport.app is the process asking for Calendar access
# (the permission was granted to the app, not to bash).
DIR="$(cd "$(dirname "$0")/.." && pwd)"
APP="$DIR/tools/CalExport.app"
mkdir -p "$DIR/data"
# Which macOS calendars go into which file (names as shown by CalExport --list). Override in
# data/calendars.env (private, not in git), e.g.  WORK_CALENDARS="Calendar"  SHARED_CALENDARS="Family,Home"
WORK_CALENDARS="Calendar"
SHARED_CALENDARS="Family"
[ -f "$DIR/data/calendars.env" ] && . "$DIR/data/calendars.env"
echo "[$(date '+%F %T')] refresh"
open -g -n --stderr "$DIR/data/export-work.err" "$APP" --args \
    --out "$DIR/data/work.ics" --calendars "$WORK_CALENDARS" --days 3
open -g -n --stderr "$DIR/data/export-shared.err" "$APP" --args \
    --out "$DIR/data/shared.ics" --calendars "$SHARED_CALENDARS" --days 3

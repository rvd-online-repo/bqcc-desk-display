# Desk strip

Clock, weather and calendar widgets side by side on the 1600×600 BQCC screen,
styled after iOS StandBy widgets. Written in C with LVGL 9.2, so the same code
runs on a Mac (SDL window) and on the board (Linux framebuffer).

![preview](../docs/preview.png)

## Build & run on the Mac

```bash
make              # needs: brew install sdl2, Xcode command line tools
make preview      # renders build/preview.png from built-in sample data
cp strip.conf.example strip.conf && make run    # live window with real weather/calendar
```

Snapshot options: `build/sdl/strip --snapshot out.ppm [--mock] [--at "2026-12-01 14:37"] [--config strip.conf]`.

## What it shows

| Card | Content | Source |
|---|---|---|
| Clock | HH:MM, weekday + date, ISO week | system time (NTP on the device) |
| Weather | place, temperature, condition, high/low, Now + next 4 hours with icons; background gradient follows conditions and day/night | [Open-Meteo](https://open-meteo.com) (free, no key) |
| Calendar | weekday + date, today's remaining events, then tomorrow's; colour bar per calendar | one or more `.ics` links or files |

Languages: English and Dutch (`lang = nl`).

## Calendars from macOS Calendar (Exchange, iCloud, …)

`tools/CalExport.app` writes events from the macOS Calendar app to `.ics` files in
`data/` (recurring meetings expanded by macOS; declined, cancelled and free events skipped).

Build the app once (Xcode command line tools), then pick your calendars:

```bash
mkdir -p tools/CalExport.app/Contents/MacOS
swiftc -O tools/calexport.swift -o tools/CalExport.app/Contents/MacOS/calexport && codesign -f -s - tools/CalExport.app
open -n -W --stdout /dev/stdout tools/CalExport.app --args --list      # calendar names
tools/refresh-calendars.sh                                             # writes data/work.ics + data/shared.ics
```

Which calendars go into `work.ics` and `shared.ics` is set in `data/calendars.env`
(`WORK_CALENDARS="Calendar"`, `SHARED_CALENDARS="Family"`; comma-separated names).
macOS asks for Calendar access on the first run, and again after a rebuild.

`tools/calserve.py` serves those two files to the unit over HTTPS on port 8443: a self-signed
key that the unit pins, plus a secret path token. `python3 tools/calserve.py --unit-conf` writes
`data/calserve/unit.conf`, the calendar lines for the unit, which `linux-build/stage-rootfs.sh`
puts into the image. Give the Mac a fixed LAN address (a DHCP reservation): the URLs contain it.

Two LaunchAgents keep this running: the export every 15 minutes, and the server.

```bash
tools/launchd/install.sh           # install + start both
tools/launchd/install.sh remove    # stop + remove both
```

`data/` contains your meeting titles, keys and token: it stays local (chmod 700, in `.gitignore`).

Don't need the Mac in the loop? Put public or secret ICS links (iCloud, Google, Outlook) as
`calendar =` lines in `strip.conf` instead. Without `data/calserve/unit.conf`,
`stage-rootfs.sh` copies those lines to the unit.

## Layout

- `src/main.c`: backends (SDL / fbdev+evdev / snapshot), main loop, background refresh thread
- `src/ui.c`: the three cards, fonts, multi-colour weather icons built from layered glyphs
- `src/weather.c`: Open-Meteo fetch + parse (cJSON)
- `src/calendar.c`: .ics parser with recurring events (RRULE, EXDATE, RECURRENCE-ID),
  Windows/IANA time zones, and free/busy-only feeds (Outlook "availability only" links)
- `src/net.c`: libcurl fetch / local file read
- `third_party/`: LVGL v9.2.2, cJSON 1.7.18, Inter (OFL) and Material Icons (Apache-2.0) fonts

## On the unit

`../linux-build/build-apps.sh` cross-builds it (`make TARGET=fbdev`, linked against the SDK's
libcurl), and the SD image starts it as `deskstrip --config /etc/strip.conf --rotate 270`. The
panel is natively 600×1600 (portrait), hence the rotation.

## Notes

- Check calendar output with `build/sdl/strip --config strip.conf --dump-calendar [--at "YYYY-MM-DD HH:MM"]`.
- Time zones use built-in EU/US daylight-saving rules for the common Windows/IANA zone names;
  other zones fall back to device-local time.
- `cache_dir` keeps the last good copy of each calendar; the card shows "Updated HH:MM" when it is stale.

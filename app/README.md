# Application based on c606-oss

Copy of HighwayStar/c606-oss (GPL-3.0-or-later), see `UPSTREAM.md`. Build only: `tools/app_build/run.sh`.

**Do not flash this image.** It has not been run on a device by this project and no install procedure exists; USB
storage is stubbed out.

## Storage rules (2026-12-08)
- Writes happen only under `openvelo/` on the eMMC, and only if `openvelo/LAYOUT` contains `openvelo-layout 1`. The
  firmware creates neither. Without them settings, rides, logs and the A-GPS cache are not saved (a message says so at boot).
- Settings and last position: two-slot files in `openvelo/config/` (`ov_slot.c`). Rides: `rides/`. Routes: `routes/`.
- No NVS: `nvs_flash_init` is not linked. Wi-Fi credentials are not stored. ESP-IDF's Wi-Fi and PHY libraries still
  reference NVS write functions; their NVS options are off in `sdkconfig.defaults`.
- The only files removed are the A-GPS cache's own temporary files. No ride deletion, no log rotation.
- The USB console reads and drives the UI; it has no file write, rename or raw nRF command.
- Not done: free-space reserve and the manifest of `docs/architecture/emmc-file-policy.md`.

## Our screens (2026-12-08, step 3 part 1)
The first page of a ride is `ui_engine`'s "Corsa" page (`ov_ride.c`), built from `firmware/components/`. It follows the
application's theme and replaces that page's header with its own status bar. The c606-oss data pages follow it. No
route is passed yet, so the climb box shows "PERCORSO --"; no gradient source, altitude stands in its place. Labels are
Italian only. Rendered on the PC with made-up values; never run on a device.

## Mini menu and keys (step 3 part 2)
CC700 Pro: left key (index 1, **not verified** as the left one) changes page; right key starts a ride, and during a
ride makes a manual pause and opens the mini menu (`ov_mini.c`, shared with the PC preview): Home (settings), Percorsi
(route list), Riprendi, Stop (asks first, then saves). Left moves, right selects. Holding the right key still ends the
ride. No manual lap key any more (auto lap stays). The settings menu keeps upstream keys: power key selects.

## Page customisation (step 3 part 3)
- Our pages are read from `openvelo/config/screens/page1.json` .. `page10.json` (format `openvelo.screen`, the files the
  PC preview editor writes), up to the first missing one; with none, one built-in page. Read once at start.
- On the device, holding a value or clock box lists what it can show (touch, or left = next, right = choose). The page
  file is replaced through `<name>.new`, the previous one kept as `<name>.old` (`ov_slot.c`, host test).
- Layout, number of pages and the climb/map boxes can only be changed from the PC. The choices are the sources the
  application has data for; no gradient or ascent yet.
- Our pages ignore the manifest of the eMMC policy, as the rest of `app/`.

## Waypoints of a route (2026-12-08)
- The `<wpt>` elements of the route's GPX within 75 m of the track, at most 64, also when ridden reversed; a point
  passed twice (out and back) appears twice. Names are cut to 18 characters, accents removed.
- Shown only in the climb box: name and distance of the next one, when no climb is under way or within 2 km. Not drawn
  on the map; not shown more than 50 m off the route. A GPX the strict reader refuses gives no waypoints.
- Reading them is a second pass over the file on route load; its time on the device is not measured.

## Climbs of a route (2026-12-08)
- Copy only the GPX to `openvelo/routes/` and choose it under Route. The device finds the climbs itself from the
  elevations in the file (`firmware/components/nav/src/ovclimb.c`, a C port of the PC detection with its default,
  provisional parameters; `make climb-c-test` compares the two). Reversed routes work: climbs are searched again.
- The climb box shows the next climb from 2 km before it, then distance and ascent left with the profile
  (`ov_climb.c`, `make climb-app-test`). More than 50 m off the route, no climb is shown.
- No climbs for: a GPX without `<ele>`, recorded rides, rides without a route. Long routes are thinned by the
  application before the search, so results can differ slightly from the PC's. At most 128 climbs.
- Time and memory of the search on the device are not measured (it runs in the interface task on route load).

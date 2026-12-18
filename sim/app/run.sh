#!/bin/sh
# Builds the firmware simulator and serves it on http://127.0.0.1:8701/. Maps come from MAPS (not in the repo).
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/../.."
MAPS=${MAPS:-$HOME/.cache/openvelo-maps/out}
O=build/appsim
sh sim/app/build.sh
mkdir -p $O/card/openvelo/maps $O/card/openvelo/routes
echo "openvelo-layout 1" > $O/card/openvelo/LAYOUT
ln -sf "$MAPS/bergamo-viaggio.map" $O/card/openvelo/maps/bergamo-viaggio.map
ln -sf "$MAPS/comuni.ovtowns" $O/card/openvelo/maps/comuni.ovtowns
[ -f "$MAPS/bergamo.ovroads" ] && ln -sf "$MAPS/bergamo.ovroads" $O/card/openvelo/maps/bergamo.ovroads   # tools/gen_roads.py
[ -s $O/track.txt ] || python3 -B -I sim/app/demo_route.py "$MAPS/strade.osm" $O/track.txt 45.6940 9.6600 45.7040 9.6700
{ echo '<?xml version="1.0"?><gpx version="1.1"><trk><trkseg>'
  while read -r lat lon; do echo "<trkpt lat=\"$lat\" lon=\"$lon\"></trkpt>"; done < $O/track.txt
  echo '</trkseg></trk></gpx>'; } > $O/card/openvelo/routes/demo.gpx
python3 -B -I sim/app/climb_route.py $O/track.txt $O/card/openvelo/routes/salita.gpx   # a route with a climb; OV_SIM_ROUTE=salita.gpx uses it
ls $O/card/openvelo/rides/*.fit >/dev/null 2>&1 || python3 -B -I sim/app/demo_rides.py $O/track.txt $O/card/openvelo/rides   # made-up rides for the history
exec python3 -B -I sim/app/server.py $O/sim_app $O/card $O/track.txt ${PORT:-8701}

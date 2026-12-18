/* SPDX-License-Identifier: GPL-3.0-or-later
 * The single table of data sources. The firmware and the generator of datasources.json both compile it.
 *
 * Stability rules (docs/architecture/data-sources-and-caps.md): the string id, type, quantity and unit of a released
 * source never change, enum values are append-only, and test/golden/datasource_ids.txt records them.
 * The C symbol and its numeric value are NOT stable: files and protocols carry the string id only.
 *
 * DS(symbol, id, type, quantity, canonical SI unit, display decimals, stale_ms, enum values "a|b|c" or NULL)
 * Display decimals refer to the unit the UI shows (e.g. km/h), not to the canonical unit.
 * stale_ms 0 = the value never goes stale (event-driven state or accumulated total).
 * stale_ms values are provisional: no producer exists yet and nothing was measured. */
DS(SPEED_CURRENT,      "speed.current",           NUMBER, speed,          "m/s", 1, 3000,  NULL)
DS(SPEED_AVERAGE,      "speed.average",           NUMBER, speed,          "m/s", 1, 0,     NULL)
DS(SPEED_MAX,          "speed.max",               NUMBER, speed,          "m/s", 1, 0,     NULL)
DS(DISTANCE_TOTAL,     "distance.total",          NUMBER, distance,       "m",   2, 0,     NULL)
DS(TIME_ELAPSED,       "time.elapsed",            NUMBER, duration,       "s",   0, 0,     NULL)
DS(TIME_MOVING,        "time.moving",             NUMBER, duration,       "s",   0, 0,     NULL)
DS(ALTITUDE_CURRENT,   "altitude.current",        NUMBER, altitude,       "m",   0, 3000,  NULL)
DS(ASCENT_TOTAL,       "ascent.total",            NUMBER, altitude,       "m",   0, 0,     NULL)
DS(ASCENT_RATE,        "ascent.rate",             NUMBER, vertical_speed, "m/s", 0, 5000,  NULL)
DS(GRADIENT_CURRENT,   "gradient.current",        NUMBER, ratio,          "1",   1, 5000,  NULL)
DS(POSITION_LATITUDE,  "position.latitude",       NUMBER, angle,          "rad", 5, 3000,  NULL)
DS(POSITION_LONGITUDE, "position.longitude",      NUMBER, angle,          "rad", 5, 3000,  NULL)
DS(POSITION_HEADING,   "position.heading",        NUMBER, angle,          "rad", 0, 3000,  NULL)
DS(GNSS_FIX,           "gnss.fix",                ENUM,   none,           "",    0, 3000,  "none|2d|3d")
DS(HEART_RATE_CURRENT, "heart_rate.current",      NUMBER, frequency,      "Hz",  0, 5000,  NULL)
DS(CADENCE_CURRENT,    "cadence.current",         NUMBER, frequency,      "Hz",  0, 5000,  NULL)
DS(POWER_CURRENT,      "power.current",           NUMBER, power,          "W",   0, 3000,  NULL)
DS(TEMPERATURE,        "temperature.current",     NUMBER, temperature,    "K",   0, 30000, NULL)
DS(BATTERY_LEVEL,      "battery.level",           NUMBER, ratio,          "1",   0, 60000, NULL)
DS(BATTERY_CHARGING,   "battery.charging",        BOOL,   none,           "",    0, 60000, NULL)
DS(NAV_TURN_DISTANCE,  "nav.turn.distance",       NUMBER, distance,       "m",   0, 3000,  NULL)
DS(NAV_TURN_TYPE,      "nav.turn.type",           ENUM,   none,           "",    0, 3000, \
   "straight|slight_left|left|sharp_left|slight_right|right|sharp_right|u_turn|roundabout|arrive")
DS(NAV_TURN_STREET,    "nav.turn.street",         TEXT,   none,           "",    0, 3000,  NULL)
DS(NAV_DEST_DISTANCE,  "nav.destination.distance", NUMBER, distance,      "m",   1, 3000,  NULL)
DS(NAV_OFF_ROUTE,      "nav.off_route",           BOOL,   none,           "",    0, 3000,  NULL)
DS(CLIMB_ACTIVE,       "climb.active",            BOOL,   none,           "",    0, 5000,  NULL)
DS(CLIMB_DISTANCE_REM, "climb.distance_remaining", NUMBER, distance,      "m",   1, 5000,  NULL)
DS(CLIMB_ASCENT_REM,   "climb.ascent_remaining",  NUMBER, altitude,       "m",   0, 5000,  NULL)
DS(GEAR_REAR,          "gear.rear",               NUMBER, count,          "1",   0, 10000, NULL)
DS(GEAR_FRONT,         "gear.front",              NUMBER, count,          "1",   0, 10000, NULL)
DS(SHIFT_BATTERY,      "gear.battery",            NUMBER, ratio,          "1",   0, 60000, NULL)

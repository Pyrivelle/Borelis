PRAGMA foreign_keys=ON;
CREATE TABLE IF NOT EXISTS Vessel (
 id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL, mmsi TEXT NOT NULL UNIQUE CHECK(length(mmsi)=9),
 class TEXT NOT NULL, crew INTEGER NOT NULL CHECK(crew>=0), equipment TEXT, comms TEXT,
 managed INTEGER NOT NULL CHECK(managed IN (0,1)), initial_own INTEGER NOT NULL CHECK(initial_own IN (0,1))
);
CREATE UNIQUE INDEX IF NOT EXISTS preferred_ship ON Vessel(initial_own) WHERE initial_own=1;
CREATE TABLE IF NOT EXISTS VesselState (
 vessel_id TEXT PRIMARY KEY NOT NULL REFERENCES Vessel(id) ON DELETE CASCADE,
 lon REAL NOT NULL CHECK(lon BETWEEN -180 AND 180), lat REAL NOT NULL CHECK(lat BETWEEN -90 AND 90),
 speed_kn REAL NOT NULL CHECK(speed_kn>=0), heading_deg REAL NOT NULL CHECK(heading_deg>=0 AND heading_deg<360),
 navigation TEXT NOT NULL, link TEXT NOT NULL, distress_utc TEXT, emergency TEXT, risks TEXT
);
CREATE TABLE IF NOT EXISTS RescueStation (
 id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL, type TEXT NOT NULL CHECK(type IN ('center','base')),
 lon REAL NOT NULL CHECK(lon BETWEEN -180 AND 180), lat REAL NOT NULL CHECK(lat BETWEEN -90 AND 90),
 region TEXT, contact TEXT, support TEXT
);
CREATE TABLE IF NOT EXISTS RescueResource (
 id TEXT PRIMARY KEY NOT NULL, type TEXT NOT NULL CHECK(type IN ('ship','plane','helicopter')),
 vessel_id TEXT UNIQUE REFERENCES Vessel(id), station_id TEXT NOT NULL REFERENCES RescueStation(id),
 aircraft_name TEXT, lon REAL, lat REAL, speed_kn REAL, heading_deg REAL, task TEXT NOT NULL,
 CHECK((type='ship' AND vessel_id IS NOT NULL AND aircraft_name IS NULL AND lon IS NULL AND lat IS NULL AND speed_kn IS NULL AND heading_deg IS NULL)
 OR (type<>'ship' AND vessel_id IS NULL AND aircraft_name IS NOT NULL AND lon IS NOT NULL AND lat IS NOT NULL AND speed_kn IS NOT NULL AND heading_deg IS NOT NULL AND lon BETWEEN -180 AND 180 AND lat BETWEEN -90 AND 90 AND speed_kn>=0 AND heading_deg>=0 AND heading_deg<360))
);
CREATE TABLE IF NOT EXISTS RescueCapability (
 resource_id TEXT PRIMARY KEY NOT NULL REFERENCES RescueResource(id) ON DELETE CASCADE,
 ice_m REAL CHECK(ice_m>=0), range_km REAL NOT NULL CHECK(range_km>=0),
 capacity INTEGER NOT NULL CHECK(capacity>=0), services TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS IceDataset (
 product_date TEXT NOT NULL, source TEXT NOT NULL, path TEXT NOT NULL, sha256 TEXT NOT NULL,
 marginal_count INTEGER NOT NULL, pack_count INTEGER NOT NULL, indexed_utc TEXT NOT NULL,
 PRIMARY KEY(product_date,source,sha256)
);
CREATE TABLE IF NOT EXISTS TrackPoint (
 object_id TEXT NOT NULL, utc_ms INTEGER NOT NULL, lon REAL NOT NULL, lat REAL NOT NULL,
 PRIMARY KEY(object_id,utc_ms)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS Simulation (
 singleton INTEGER PRIMARY KEY CHECK(singleton=1), utc_ms INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS UpdateClock(object_id TEXT PRIMARY KEY NOT NULL,updated_ms INTEGER NOT NULL);
PRAGMA user_version=1;

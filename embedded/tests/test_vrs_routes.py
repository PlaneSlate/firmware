import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("vrs_builder", Path(__file__).resolve().parents[1] / "tools/build_vrs_routes.py")
vrs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vrs)


class VrsBuildTests(unittest.TestCase):
    def test_index_and_atomic_update(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            airports, routes, database, sd = root / "airports.csv", root / "routes.csv", root / "database.bin", root / "sd"
            airports.write_text("ICAO,IATA,Latitude,Longitude,Location\nLIRF,FCO,41.8,12.2,Rome\nEHAM,AMS,52.3,4.7,Amsterdam\nEGLL,LHR,51.4,-0.4,London\n", encoding="utf-8")
            routes.write_text("Callsign,AirportCodes\nITY110,LIRF-EHAM\nBAW1,EGLL-LIRF-EHAM\nBAD1,XXXX-EHAM\n", encoding="utf-8")
            count = vrs.build(routes, airports, database)
            self.assertEqual(count, 2)
            body = database.read_bytes()
            magic, entries, total, airport_start, airport_count, _, _ = struct.unpack_from("<8sIIIIII", body)
            self.assertEqual((magic, entries, total, airport_count), (b"PSVRS002", 2, len(body), 3))
            keys = []
            for i in range(entries):
                key, offset, length = struct.unpack_from("<16sII", body, 32 + i * 24)
                key = key.rstrip(b"\0").decode()
                airport_ids = struct.unpack_from("<" + "I" * (length // 4), body, offset)
                payload = [struct.unpack_from("<5s4s7xdd64s", body, airport_start + airport * 96)[0].rstrip(b"\0").decode() for airport in airport_ids]
                self.assertEqual(payload, ["EGLL", "LIRF", "EHAM"] if key == "BAW1" else ["LIRF", "EHAM"])
                keys.append(key)
            self.assertEqual(keys, ["BAW1", "ITY110"])
            vrs.install(database, sd, count)
            first = vrs.slot(sd / "vrs-current.a")
            self.assertGreater(first[0], 0)
            vrs.install(database, sd, count)
            second = vrs.slot(sd / "vrs-current.b")
            self.assertGreater(second[0], first[0])
            # Interrupted next write cannot remove the previous committed manifest.
            (sd / "vrs-current.a").write_bytes(b"PS2\n3\ninvalid")
            self.assertIsNone(vrs.slot(sd / "vrs-current.a"))
            self.assertEqual(vrs.slot(sd / "vrs-current.b"), second)

    def test_schema_and_ambiguity(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            airports, routes = root / "a.csv", root / "r.csv"
            airports.write_text("ICAO,IATA,Latitude,Longitude,Location\nLIRF,FCO,41.8,12.2,Rome\nEHAM,AMS,52.3,4.7,Amsterdam\n", encoding="utf-8")
            routes.write_text("Callsign,AirportCodes\nITY1,LIRF-EHAM\nITY1,EHAM-LIRF\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                vrs.build(routes, airports, root / "out.bin")
            routes.write_text("unknown,data\na,b\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                vrs.build(routes, airports, root / "out.bin")


if __name__ == "__main__":
    unittest.main()

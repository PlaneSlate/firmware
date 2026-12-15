"""Build/update an optional SD route index from the real VRS CSV schemas.

Run daily with --download. Downloads stream to disk, not into ESP32 RAM.
The SD commit uses the same alternating PS2 manifests as AtomicStore.
No source code from VRS/LibreWXR is embedded in firmware.
"""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import struct
import tempfile
import time
import urllib.request

SOURCES = {"routes": "https://vrs-standing-data.adsb.lol/routes.csv",
           "airports": "https://vrs-standing-data.adsb.lol/airports.csv"}
CODE = re.compile(r"[A-Z0-9]{2,12}\Z")


def download(url, target, max_bytes):
    total = 0
    with urllib.request.urlopen(url, timeout=30) as response, target.open("wb") as out:
        while chunk := response.read(65536):
            total += len(chunk)
            if total > max_bytes:
                raise ValueError("VRS CSV exceeds download limit")
            out.write(chunk)


def build(routes_path, airports_path, output):
    airports = {}
    with airports_path.open(encoding="utf-8-sig", newline="") as source:
        reader = csv.DictReader(source)
        if not {"ICAO", "IATA", "Latitude", "Longitude", "Location"} <= set(reader.fieldnames or []):
            raise ValueError("Unexpected VRS airports.csv schema")
        for row in reader:
            try:
                lat, lon = float(row["Latitude"]), float(row["Longitude"])
            except (ValueError, TypeError):
                continue
            if re.fullmatch("[A-Z0-9]{4}", row["ICAO"]) and math.isfinite(lat) and math.isfinite(lon) and -90 <= lat <= 90 and -180 <= lon <= 180:
                airports[row["ICAO"]] = {"icao": row["ICAO"], "iata": row["IATA"], "lat": lat, "lon": lon, "location": row["Location"][:120]}
    records = {}
    with routes_path.open(encoding="utf-8-sig", newline="") as source:
        reader = csv.DictReader(source)
        if not {"Callsign", "AirportCodes"} <= set(reader.fieldnames or []):
            raise ValueError("Unexpected VRS routes.csv schema")
        for row in reader:
            callsign = row["Callsign"].strip().upper()
            codes = row["AirportCodes"].split("-")
            if not CODE.fullmatch(callsign) or not 2 <= len(codes) <= 12 or any(c not in airports for c in codes):
                continue
            payload = tuple(codes)
            if callsign in records and records[callsign] != payload:
                # Ambiguous standing-data records must never choose an arbitrary itinerary.
                records[callsign] = None
            else:
                records.setdefault(callsign, payload)
    records = sorted((key, value) for key, value in records.items() if value is not None)
    if not records:
        raise ValueError("No valid VRS routes; old database remains active")
    if len(records) > 2_000_000:
        raise ValueError("Route count exceeds firmware limit")
    airport_ids = {key: i for i, key in enumerate(sorted(airports))}
    airport_offset = 32 + 24 * len(records)
    offset = airport_offset + 96 * len(airport_ids)
    total = offset + sum(4 * len(body) for _, body in records)
    if total > 128 * 1024 * 1024:
        raise ValueError("VRS index exceeds firmware size limit")
    with output.open("wb") as out:
        out.write(struct.pack("<8sIIIIII", b"PSVRS002", len(records), total, airport_offset, len(airport_ids), int(time.time()), 0))
        for key, payload in records:
            out.write(struct.pack("<16sII", key.encode(), offset, 4 * len(payload)))
            offset += 4 * len(payload)
        for key in airport_ids:
            airport = airports[key]
            # Never truncate in the middle of a UTF-8 character.
            name = airport["location"].encode()[:63].decode("utf-8", errors="ignore").encode()
            iata = airport["iata"] if re.fullmatch("[A-Z]{3}", airport["iata"]) else ""
            out.write(struct.pack("<5s4s7xdd64s", key.encode(), iata.encode(), airport["lat"], airport["lon"], name))
        for _, payload in records:
            out.write(struct.pack("<" + "I" * len(payload), *(airport_ids[code] for code in payload)))
        out.flush()
        os.fsync(out.fileno())
    return len(records)


def slot(path):
    if not path.exists():
        return None
    try:
        magic, generation, length, digest, payload = path.read_bytes().split(b"\n", 4)
        header = b"\n".join([magic, generation, length]) + b"\n"
        if magic != b"PS2" or len(payload) != int(length) or hashlib.sha256(header + payload).hexdigest().encode() != digest:
            return None
        return int(generation), json.loads(payload)
    except (ValueError, OSError, TypeError):
        return None


def install(database, sd_root, count):
    """Stage and verify immutable data before replacing only the inactive manifest."""
    with database.open("rb") as source:
        header = source.read(32)
        magic, entries, size, _, _, generated, _ = struct.unpack("<8sIIIIII", header)
        if magic != b"PSVRS002" or entries != count or size != database.stat().st_size or generated < 1704067200:
            raise ValueError("Invalid VRS index; previous database retained")
        source.seek(0)
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    relative = f"planeslate/vrs/{digest}.bin"
    target = sd_root / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    staging = target.with_suffix(".tmp")
    with database.open("rb") as src, staging.open("wb") as dst:
        while block := src.read(65536):
            dst.write(block)
        dst.flush()
        os.fsync(dst.fileno())
    with staging.open("rb") as staged:
        if hashlib.file_digest(staged, "sha256").hexdigest() != digest:
            raise ValueError("Staged VRS digest mismatch; previous database retained")
    os.replace(staging, target)
    manifests = [(slot(sd_root / f"vrs-current.{suffix}"), suffix) for suffix in ("a", "b")]
    valid = [(s, suffix) for s, suffix in manifests if s]
    old, suffix = max(valid, default=((0, {}), "b"), key=lambda item: item[0][0])
    payload = json.dumps({"path": relative, "sha256": digest, "version": time.strftime("%Y%m%dT%H%M%SZ", time.gmtime(generated)), "updated": generated, "installed": int(time.time()), "routes": count, "license": "CC0-1.0"}, separators=(",", ":")).encode()
    # Timestamp generations also advance when a freshly built SD ZIP replaces
    # an older package made by another build machine.
    generation = max(old[0] + 1, int(time.time()))
    header = f"PS2\n{generation}\n{len(payload)}\n".encode()
    encoded = header + hashlib.sha256(header + payload).hexdigest().encode() + b"\n" + payload
    inactive = sd_root / ("vrs-current.b" if suffix == "a" else "vrs-current.a")
    with inactive.open("wb") as dst:
        dst.write(encoded)
        dst.flush()
        os.fsync(dst.fileno())
    if not slot(inactive):
        raise ValueError("Manifest verification failed; previous slot remains available")
    # Keep both committed generations for rollback; prune only this builder's binaries.
    retained = {s[1].get("path") for suffix in ("a", "b") if (s := slot(sd_root / f"vrs-current.{suffix}"))}
    for obsolete in target.parent.glob("*.bin"):
        if re.fullmatch(r"[0-9a-f]{64}\.bin", obsolete.name) and obsolete.relative_to(sd_root).as_posix() not in retained:
            if not obsolete.resolve().is_relative_to(sd_root.resolve()):
                raise ValueError("Refusing to prune a file outside the selected SD root")
            obsolete.unlink()
    return {"routes": count, "bytes": target.stat().st_size, "sha256": digest, "path": str(target)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--routes", type=Path)
    parser.add_argument("--airports", type=Path)
    parser.add_argument("--download", action="store_true")
    parser.add_argument("--sd-root", type=Path, required=True)
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()
    if args.download and not args.force:
        current = [s for suffix in ("a", "b") if (s := slot(args.sd_root / f"vrs-current.{suffix}"))]
        if current and time.time() - max(current, key=lambda s: s[0])[1].get("updated", 0) < 86400:
            print("VRS database is less than one day old; no download needed")
            return
    with tempfile.TemporaryDirectory(prefix="planeslate-vrs-") as temporary:
        temp = Path(temporary)
        if args.download:
            for name, url in SOURCES.items():
                download(url, temp / f"{name}.csv", 64 * 1024 * 1024)
            args.routes, args.airports = temp / "routes.csv", temp / "airports.csv"
        if not args.routes or not args.airports:
            parser.error("Supply --routes and --airports, or --download")
        database = temp / "routes.bin"
        count = build(args.routes, args.airports, database)
        print(json.dumps(install(database, args.sd_root, count), indent=2))


if __name__ == "__main__":
    main()

from __future__ import annotations

import math


EARTH_RADIUS_KM = 6371.0088


def haversine_km(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    p1 = math.radians(lat1)
    p2 = math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * EARTH_RADIUS_KM * math.asin(math.sqrt(a))


def bearing_deg(lat1: float, lon1: float, lat2: float, lon2: float) -> int:
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dl = math.radians(lon2 - lon1)
    y = math.sin(dl) * math.cos(p2)
    x = math.cos(p1) * math.sin(p2) - math.sin(p1) * math.cos(p2) * math.cos(dl)
    return int(round((math.degrees(math.atan2(y, x)) + 360) % 360))


def inside_square_map(
    aircraft_lat: float | None,
    aircraft_lon: float | None,
    center_lat: float,
    center_lon: float,
    map_size_km: float,
) -> bool:
    """Approximate square map clipping around a center point.

    map_size_km is the full side length, matching the Settings WebUI.
    """
    if aircraft_lat is None or aircraft_lon is None:
        return False
    half = map_size_km / 2.0
    north_south = haversine_km(center_lat, center_lon, aircraft_lat, center_lon)
    east_west = haversine_km(center_lat, center_lon, center_lat, aircraft_lon)
    return north_south <= half and east_west <= half

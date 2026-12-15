"""Resolve painted partner brands for regional airline operators."""
from __future__ import annotations

import json
import re
from pathlib import Path

from .airlines import AirlineInfo

PARTNER_IDENTITIES = {
    "alaska": AirlineInfo("ASA", "AS", "Alaska Airlines", "United States", "US", "Alaska Airlines"),
    "american": AirlineInfo("AAL", "AA", "American Eagle", "United States", "US", "American Eagle"),
    "delta": AirlineInfo("DAL", "DL", "Delta Connection", "United States", "US", "Delta Connection"),
    "united": AirlineInfo("UAL", "UA", "United Express", "United States", "US", "United Express"),
    "air_canada": AirlineInfo("ACA", "AC", "Air Canada Express", "Canada", "CA", "Air Canada Express"),
}

REGIONAL_OPERATORS = {
    "SKW": {"name": "SkyWest Airlines", "aliases": ("skywest",), "partners": ("alaska", "american", "delta", "united")},
    "RPA": {"name": "Republic Airways", "aliases": ("republic airways", "republic airlines", "republic airline"), "partners": ("american", "delta", "united")},
    "ENY": {"name": "Envoy Air", "aliases": ("envoy air",), "partners": ("american",)},
    "ASH": {"name": "Mesa Airlines", "aliases": ("mesa airlines",), "partners": ("united",)},
    "QXE": {"name": "Horizon Air", "aliases": ("horizon air",), "partners": ("alaska",)},
    "JZA": {"name": "Jazz Aviation", "aliases": ("jazz aviation", "air canada jazz"), "partners": ("air_canada",)},
    "SKV": {"name": "Sky Regional Airlines", "aliases": ("sky regional",), "partners": ("air_canada",)},
}

MARKETING_PREFIXES = {
    "AS": "alaska", "ASA": "alaska", "AA": "american", "AAL": "american",
    "DL": "delta", "DAL": "delta", "UA": "united", "UAL": "united",
    "AC": "air_canada", "ACA": "air_canada",
}

PARTNER_HUBS = {
    "alaska": {"SEA", "PDX"},
    "american": {"DFW", "PHX", "CLT", "DCA", "MIA", "PHL"},
    "delta": {"ATL", "DTW", "MSP", "SLC"},
    "united": {"DEN", "EWR", "IAH", "ORD", "SFO", "IAD"},
    "air_canada": {"YYZ", "YUL", "YVR", "YYC"},
}


def _normal(value) -> str:
    return "".join(str(value or "").strip().upper().split())


def _operator(aircraft):
    callsign = _normal(getattr(aircraft, "callsign", ""))
    for code, definition in REGIONAL_OPERATORS.items():
        if callsign.startswith(code):
            return code, definition
    text = " ".join((str(getattr(aircraft, "operator", "") or ""), str(getattr(aircraft, "airline", "") or ""))).casefold()
    for code, definition in REGIONAL_OPERATORS.items():
        if any(alias in text for alias in definition["aliases"]):
            return code, definition
    return "", None


def _configured_registrations(root, operator_code) -> dict[str, str]:
    if root is None:
        return {}
    result = {}
    paths = [Path(root) / "assets" / "mappings" / "regional_livery_assignments.json"]
    if operator_code == "SKW":
        paths.append(Path(root) / "assets" / "mappings" / "skywest_livery_assignments.json")
    for path in paths:
        try:
            raw = json.loads(path.read_text(encoding="utf-8"))
            values = raw.get("registrations", {})
            if values and all(isinstance(value, dict) for value in values.values()):
                values = values.get(operator_code, {})
            result.update({_normal(reg): str(partner).strip().lower() for reg, partner in values.items()})
        except (OSError, ValueError, TypeError, json.JSONDecodeError):
            continue
    return result


def _marketing_partner(aircraft) -> str:
    metadata = aircraft.metadata if isinstance(getattr(aircraft, "metadata", None), dict) else {}
    for value in (metadata.get("marketing_flight_number"), metadata.get("flight_number"), metadata.get("callsign_iata"), metadata.get("callsign_icao"), metadata.get("airline_iata"), metadata.get("airline_icao")):
        token = _normal(value)
        match = re.match(r"^([A-Z]{2,3})\d", token)
        partner = MARKETING_PREFIXES.get(match.group(1) if match else token)
        if partner:
            return partner
    return ""


def _route_partner(aircraft, allowed) -> str:
    endpoints = {_normal(getattr(aircraft, "origin_code", "")), _normal(getattr(aircraft, "destination_code", ""))} - {""}
    matches = [partner for partner in allowed if endpoints & PARTNER_HUBS.get(partner, set())]
    return matches[0] if len(matches) == 1 else ""


def resolve_operating_livery(aircraft, root=None):
    """Return (partner identity, evidence, operator name), never an uncertain guess."""
    code, definition = _operator(aircraft)
    if definition is None:
        return None, "", ""
    allowed = definition["partners"]
    partner = _configured_registrations(root, code).get(_normal(getattr(aircraft, "registration", "")))
    # An explicitly verified Republic-branded aircraft must not inherit a
    # marketing partner or a hub-based guess.
    if code == "RPA" and partner == "republic":
        return AirlineInfo("RPA", "YX", "Republic Airways", "United States", "US", "Republic Airways"), "registration", definition["name"]
    evidence = "registration" if partner in allowed else ""
    partner = partner if partner in allowed else ""
    if not partner:
        candidate = _marketing_partner(aircraft)
        partner = candidate if candidate in allowed else ""
        evidence = "marketing_flight_number" if partner else ""
    if not partner and len(allowed) == 1:
        partner, evidence = allowed[0], "sole_partner"
    if not partner:
        partner = _route_partner(aircraft, allowed)
        evidence = "unambiguous_partner_hub" if partner else ""
    return PARTNER_IDENTITIES.get(partner), evidence, definition["name"]


def resolve_skywest_livery(aircraft, root=None):
    """Backward-compatible SkyWest helper."""
    info, evidence, operator = resolve_operating_livery(aircraft, root)
    return (info, evidence) if operator == "SkyWest Airlines" else (None, "")


def apply_operating_livery_assignment(aircraft, root=None) -> bool:
    info, evidence, operator = resolve_operating_livery(aircraft, root)
    if operator:
        if not isinstance(aircraft.metadata, dict):
            aircraft.metadata = {}
        aircraft.metadata["operating_airline"] = operator
        aircraft.metadata["livery_assignment_status"] = "resolved" if info else "partner_unresolved"
    if info is None:
        if operator:
            aircraft.metadata.pop("livery_assignment_source", None)
        return False
    if not isinstance(aircraft.metadata, dict):
        aircraft.metadata = {}
    aircraft.metadata["operating_airline"] = operator
    aircraft.metadata["livery_assignment_source"] = evidence
    aircraft.airline, aircraft.airline_country, aircraft.country_code = info.livery_name, info.country, info.country_code
    return True

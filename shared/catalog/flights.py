"""Flight identifiers used by Embedded reference generation."""
import re
from .airlines import AIRLINE_MAP

def normalize_flight_number(value: str) -> str:
    value = re.sub(r"[\s-]+", "", str(value or "").upper())
    if not re.fullmatch(r"[A-Z0-9]{2,3}\d{1,4}[A-Z]?", value):
        raise ValueError("Enter a valid flight number, for example LX123.")
    return value


def callsign_candidates(flight_number: str) -> list[str]:
    normalized = normalize_flight_number(flight_number)
    # An already supplied ICAO callsign has a known three-letter designator.
    # Otherwise public flight numbers use a two-character IATA designator,
    # which may itself contain a digit (U2, 4U, ...).
    if len(normalized) >= 4 and normalized[:3] in AIRLINE_MAP and normalized[3].isdigit():
        prefix, number = normalized[:3], normalized[3:]
    else:
        prefix, number = normalized[:2], normalized[2:]
    number_match = re.fullmatch(r"(\d{1,4})([A-Z]?)", number)
    stripped_number = number
    if number_match:
        stripped_number = f"{int(number_match.group(1))}{number_match.group(2)}"
    candidates = [normalized]
    # Public flight numbers normally use IATA while ADS-B uses the ICAO
    # operator designator (LX123 -> SWR123).
    for icao, airline in AIRLINE_MAP.items():
        if airline.iata and airline.iata.upper() == prefix:
            candidates.insert(0, f"{icao}{number}")
            if stripped_number != number:
                candidates.insert(0, f"{icao}{stripped_number}")
    if stripped_number != number:
        candidates.append(f"{prefix}{stripped_number}")
    return list(dict.fromkeys(candidates))



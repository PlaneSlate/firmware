"""PLANESLATE airline/operator mapping.

Generated from the user-completed PLANESLATE airline mapping workbook.
Keys are three-letter ICAO operator designators normally found at the
start of an ADS-B callsign. PLANESLATE names are the exact livery filename
components used in <aircraft>_<airline>.png.
"""

from __future__ import annotations

from dataclasses import dataclass
import json
import re
from pathlib import Path


@dataclass(frozen=True)
class AirlineInfo:
    icao: str
    iata: str
    name: str
    country: str
    country_code: str
    livery_name: str
    logo: dict | None = None


def _load_workbook_airlines():
    path = Path(__file__).resolve().parents[2] / "assets" / "mappings" / "airline_catalog.json"
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
        rows = payload.get("icao_map", {})

        catalog = [
            {
                "icao": code,
                **row,
            }
            for code, row in rows.items()
        ]

        mapping = {
            code: AirlineInfo(
                code,
                row.get("iata", ""),
                row.get("name", ""),
                row.get("country", ""),
                row.get("country_code", ""),
                row.get("name", ""),
                row.get("logo"),
            )
            for code, row in rows.items()
        }

        return catalog, mapping, {}
    except (OSError, ValueError, TypeError, json.JSONDecodeError):
        return [], {}, {}


AIRLINE_CATALOG, _WORKBOOK_AIRLINE_MAP, _WORKBOOK_LIVERY_OVERRIDES = _load_workbook_airlines()


AIRLINE_MAP = {
    "RGA": AirlineInfo("RGA", "", "Rega - Swiss Air Rescue", "Switzerland", "CH", "Rega - Swiss Air Rescue"),
    # User-verified additions from Overnight run 008.
    "AWH": AirlineInfo("AWH", "", "Aerowest", "Germany", "DE", "Aerowest"),
    "CXK": AirlineInfo("CXK", "", "ATP Flight School", "United States", "US", "ATP Flight School"),
    "DLX": AirlineInfo("DLX", "", "Dreamline Aviation", "United States", "US", "Dreamline Aviation"),
    "GJW": AirlineInfo("GJW", "", "Global Jet Aruba", "Aruba", "AW", "Global Jet Aruba"),
    "LDX": AirlineInfo("LDX", "", "Sparfell Luftfahrt GmbH", "Austria", "AT", "Sparfell Luftfahrt GmbH"),
    "LND": AirlineInfo("LND", "", "Direct2 LLC", "United States", "US", "Direct2 LLC"),
    "POE": AirlineInfo("POE", "", "Porter Airlines", "Canada", "CA", "Porter Airlines"),
    "SID": AirlineInfo("SID", "", "Sideral Linhas Aereas", "Brazil", "BR", "Sideral Linhas Aereas"),
    "TAI": AirlineInfo("TAI", "", "TACA International Airlines", "El Salvador", "SV", "TACA International Airlines"),
    "VOC": AirlineInfo("VOC", "", "Volaris Costa Rica", "Costa Rica", "CR", "Volaris Costa Rica"),
    # Verified Japanese operators used by the global route-coverage pipeline.
    "SNJ": AirlineInfo("SNJ", "6J", "Solaseed Air", "Japan", "JP", "Solaseed Air"),
    "SFJ": AirlineInfo("SFJ", "7G", "StarFlyer", "Japan", "JP", "StarFlyer"),
    "ADO": AirlineInfo("ADO", "HD", "AIRDO", "Japan", "JP", "AIRDO"),
    "JJP": AirlineInfo("JJP", "GK", "Jetstar Japan", "Japan", "JP", "Jetstar Japan"),
    # PlaneSlate Revision 1 – verified/user-provided overnight-test operators
    "ASL": AirlineInfo("ASL", "", "Air Serbia", "Serbia", "RS", "Air Serbia"),
    "AWG": AirlineInfo("AWG", "", "Animawings", "Romania", "RO", "Animawings"),
    "BNL": AirlineInfo("BNL", "", "Berniq Airways", "Libya", "LY", "Berniq Airways"),
    "CAO": AirlineInfo("CAO", "", "Air China Cargo", "China", "CN", "Air China Cargo"),
    "DHX": AirlineInfo("DHX", "", "DHL Air Bahrain", "Bahrain", "BH", "DHL Air Bahrain"),
    "EFW": AirlineInfo("EFW", "", "BA Euroflyer", "United Kingdom", "GB", "BA Euroflyer"),
    "EVE": AirlineInfo("EVE", "", "Iberojet", "Spain", "ES", "Iberojet"),
    "FIE": AirlineInfo("FIE", "", "FlyOne Armenia", "Armenia", "AM", "FlyOne Armenia"),
    "GEC": AirlineInfo("GEC", "", "Lufthansa Cargo", "Germany", "DE", "Lufthansa Cargo"),
    "IRB": AirlineInfo("IRB", "", "Iran Airtour", "Iran", "IR", "Iran Airtour"),
    "IZG": AirlineInfo("IZG", "", "Zagros Airlines", "Iran", "IR", "Zagros Airlines"),
    "JAV": AirlineInfo("JAV", "", "Jordan Aviation", "Jordan", "JO", "Jordan Aviation"),
    "JZR": AirlineInfo("JZR", "", "Jazeera Airways", "Kuwait", "KW", "Jazeera Airways"),
    "KNE": AirlineInfo("KNE", "", "flynas", "Saudi Arabia", "SA", "flynas"),
    "LBT": AirlineInfo("LBT", "", "Nouvelair", "Tunisia", "TN", "Nouvelair"),
    "LWA": AirlineInfo("LWA", "", "Libyan Wings", "Libya", "LY", "Libyan Wings"),
    "MAC": AirlineInfo("MAC", "", "Air Arabia Maroc", "Morocco", "MA", "Air Arabia Maroc"),
    "MGH": AirlineInfo("MGH", "", "Mavi Gök Airlines", "Türkiye", "TR", "Mavi Gök Airlines"),
    "MNB": AirlineInfo("MNB", "", "MNG Airlines", "Türkiye", "TR", "MNG Airlines"),
    "MNS": AirlineInfo("MNS", "", "MedSky Airways", "Libya", "LY", "MedSky Airways"),
    "MSC": AirlineInfo("MSC", "", "Air Cairo", "Egypt", "EG", "Air Cairo"),
    "PBD": AirlineInfo("PBD", "", "Pobeda Airlines", "Russia", "RU", "Pobeda Airlines"),
    "QNT": AirlineInfo("QNT", "", "Qanot Sharq", "Uzbekistan", "UZ", "Qanot Sharq"),
    "RYS": AirlineInfo("RYS", "", "Buzz", "Poland", "PL", "Buzz"),
    "SDR": AirlineInfo("SDR", "", "Sundair", "Germany", "DE", "Sundair"),
    "SEH": AirlineInfo("SEH", "", "SKY express", "Greece", "GR", "SKY express"),
    "SQY": AirlineInfo("SQY", "", "Vision Air", "Moldova", "MD", "Vision Air"),
    "STW": AirlineInfo("STW", "", "Southwind Airlines", "Türkiye", "TR", "Southwind Airlines"),
    "TBN": AirlineInfo("TBN", "", "Taban Air", "Iran", "IR", "Taban Air"),
    "TBZ": AirlineInfo("TBZ", "", "ATA Airlines", "Iran", "IR", "ATA Airlines"),
    "TKJ": AirlineInfo("TKJ", "", "AJet", "Türkiye", "TR", "AJet"),
    "TKN": AirlineInfo("TKN", "", "Fly Kish Airlines", "Iran", "IR", "Fly Kish Airlines"),
    "TUA": AirlineInfo("TUA", "", "Turkmenistan Airlines", "Turkmenistan", "TM", "Turkmenistan Airlines"),
    "VCJ": AirlineInfo("VCJ", "", "Avcon Jet Malta", "Malta", "MT", "Avcon Jet Malta"),
    "VRH": AirlineInfo("VRH", "", "Varesh Airlines", "Iran", "IR", "Varesh Airlines"),
    "WUK": AirlineInfo("WUK", "", "Wizz Air UK", "United Kingdom", "GB", "Wizz Air UK"),

    # User additions – Revision 71
    "WMT": AirlineInfo("WMT", "W4", "Wizz Air Malta", "Malta", "MT", "Wizz Air Malta"),
    "ANE": AirlineInfo("ANE", "YW", "Air Nostrum", "Spain", "ES", "Air Nostrum"),
    # User supplied ZU, but ISO 3166-1 alpha-2 for Uzbekistan is UZ.
    "URS": AirlineInfo("URS", "", "Silk Road Cargo", "Uzbekistan", "UZ", "Silk Road Cargo"),
    # Helvetic's own ICAO designator; registration overrides below also catch
    # SWISS-marketed wet-lease flights using SWR callsigns.
    "OAW": AirlineInfo("OAW", "2L", "Helvetic Airways", "Switzerland", "CH", "Helvetic Airways"),
    # User additions – Revision 70
    "MBU": AirlineInfo("MBU", "", "Marabu Airlines", "Estonia", "EE", "Marabu Airlines"),
    "LHX": AirlineInfo("LHX", "", "Lufthansa Citiy Airilines", "Germany", "DE", "Lufthansa City"),
    "EDW": AirlineInfo("EDW", "", "Edelweiss Air", "Switzerland", "CH", "Edelweiss Air"),
    "MMD": AirlineInfo("MMD", "", "Air Alsie", "Denmark", "DK", "Air Alsie"),
    "DWW": AirlineInfo("DWW", "", "DAS Private Jets", "Germany", "DE", "DAS Private Jets"),
    "FIA": AirlineInfo("FIA", "", "FlyOne", "Moldova", "MD", "FlyOne"),
    # User additions – Revision 68
    "BWA": AirlineInfo("BWA", "", "Carribean Airlines", "Trinidad & Tobago", "TT", "Carribean Airlines"),
    "EDV": AirlineInfo("EDV", "", "Delta Connection", "United States", "US", "Delta Connection"),
    "EJA": AirlineInfo("EJA", "", "Netjets", "United States", "US", "Netjets"),
    "GJS": AirlineInfo("GJS", "", "United Express", "United States", "US", "United Express"),
    "JRE": AirlineInfo("JRE", "", "flyExclusive", "United States", "US", "flyExclusive"),
    "JYH": AirlineInfo("JYH", "", "9 Air", "China", "CN", "9 Air"),
    "LXJ": AirlineInfo("LXJ", "", "Flexjet", "United States", "US", "Flexjet"),
    "NOK": AirlineInfo("NOK", "", "Nok Air", "Thailand", "TH", "Nok Air"),
    "PTW": AirlineInfo("PTW", "", "Pattaya Airways", "Thailand", "TH", "Pattaya Airways"),
    "RPA": AirlineInfo("RPA", "YX", "Republic Airways", "United States", "US", "Republic Airways"),
    "ENY": AirlineInfo("ENY", "MQ", "Envoy Air", "United States", "US", "Envoy Air"),
    "ASH": AirlineInfo("ASH", "YV", "Mesa Airlines", "United States", "US", "Mesa Airlines"),
    "QXE": AirlineInfo("QXE", "QX", "Horizon Air", "United States", "US", "Horizon Air"),
    "JZA": AirlineInfo("JZA", "QK", "Jazz Aviation", "Canada", "CA", "Jazz Aviation"),
    "SKV": AirlineInfo("SKV", "KV", "Sky Regional Airlines", "Canada", "CA", "Sky Regional Airlines"),
    "TLM": AirlineInfo("TLM", "", "Thai Lion Air", "Thailand", "TH", "Thai Lion Air"),
    "TVJ": AirlineInfo("TVJ", "", "Thai Vietjet Air", "Thailand", "TH", "Thai Vietjet Air"),
    "VOS": AirlineInfo("VOS", "", "Volaris El Salvador", "El Salvador", "SV", "Volaris El Salvador"),
    "WUP": AirlineInfo("WUP", "", "Wheels Up Private Jets", "United States", "US", "Wheels Up Private Jets"),
    "WWI": AirlineInfo("WWI", "", "Worldwide Jet Charter", "United States", "US", "Worldwide Jet Charter"),
    "SWR": AirlineInfo("SWR", "LX", "SWISS", "Switzerland", "CH", "SWISS"),
    "DLH": AirlineInfo("DLH", "LH", "Lufthansa", "Germany", "DE", "Lufthansa"),
    "AFR": AirlineInfo("AFR", "AF", "Air France", "France", "FR", "Air France"),
    "KLM": AirlineInfo("KLM", "KL", "KLM", "Netherlands", "NL", "KLM"),
    "BAW": AirlineInfo("BAW", "BA", "British Airways", "United Kingdom", "GB", "British Airways"),
    "EZY": AirlineInfo("EZY", "U2", "easyJet", "United Kingdom", "GB", "easyJet"),
    "EZS": AirlineInfo("EZS", "DS", "easyJet Switzerland", "Switzerland", "CH", "easyJet"),
    "EWG": AirlineInfo("EWG", "EW", "Eurowings", "Germany", "DE", "Eurowings"),
    "CFG": AirlineInfo("CFG", "DE", "Condor", "Germany", "DE", "Condor"),
    "RYR": AirlineInfo("RYR", "FR", "Ryanair", "Ireland", "IE", "Ryanair"),
    "WZZ": AirlineInfo("WZZ", "W6", "Wizz Air", "Hungary", "HU", "Wizz Air"),
    "VLG": AirlineInfo("VLG", "VY", "Vueling", "Spain", "ES", "Vueling"),
    "IBE": AirlineInfo("IBE", "IB", "Iberia", "Spain", "ES", "Iberia"),
    "IBS": AirlineInfo("IBS", "I2", "Iberia Express", "Spain", "ES", "Iberia Express"),
    "AEA": AirlineInfo("AEA", "UX", "Air Europa", "Spain", "ES", "Air Europa"),
    "TAP": AirlineInfo("TAP", "TP", "TAP Air Portugal", "Portugal", "PT", "TAP Air Portugal"),
    "SAS": AirlineInfo("SAS", "SK", "SAS", "Sweden", "SE", "SAS"),
    "FIN": AirlineInfo("FIN", "AY", "Finnair", "Finland", "FI", "Finnair"),
    "ICE": AirlineInfo("ICE", "FI", "Icelandair", "Iceland", "IS", "Icelandair"),
    "LOT": AirlineInfo("LOT", "LO", "LOT Polish Airlines", "Poland", "PL", "LOT Polish Airlines"),
    "AUA": AirlineInfo("AUA", "OS", "Austrian Airlines", "Austria", "AT", "Austrian Airlines"),
    "BEL": AirlineInfo("BEL", "SN", "Brussels Airlines", "Belgium", "BE", "Brussels Airlines"),
    "ITY": AirlineInfo("ITY", "AZ", "ITA Airways", "Italy", "IT", "ITA Airways"),
    "AEE": AirlineInfo("AEE", "A3", "Aegean Airlines", "Greece", "GR", "Aegean Airlines"),
    "THY": AirlineInfo("THY", "TK", "Turkish Airlines", "Türkiye", "TR", "Turkish Airlines"),
    "PGT": AirlineInfo("PGT", "PC", "Pegasus Airlines", "Türkiye", "TR", "Pegasus Airlines"),
    "ELY": AirlineInfo("ELY", "LY", "El Al", "Israel", "IL", "El Al"),
    "MSR": AirlineInfo("MSR", "MS", "EgyptAir", "Egypt", "EG", "EgyptAir"),
    "RAM": AirlineInfo("RAM", "AT", "Royal Air Maroc", "Morocco", "MA", "Royal Air Maroc"),
    "TAR": AirlineInfo("TAR", "TU", "Tunisair", "Tunisia", "TN", "Tunisair"),
    "DAH": AirlineInfo("DAH", "AH", "Air Algérie", "Algeria", "DZ", "Air Algérie"),
    "ETH": AirlineInfo("ETH", "ET", "Ethiopian Airlines", "Ethiopia", "ET", "Ethiopian Airlines"),
    "KQA": AirlineInfo("KQA", "KQ", "Kenya Airways", "Kenya", "KE", "Kenya Airways"),
    "SAA": AirlineInfo("SAA", "SA", "South African Airways", "South Africa", "ZA", "South African Airways"),
    "LNK": AirlineInfo("LNK", "4Z", "Airlink", "South Africa", "ZA", "Airlink"),
    "CEM": AirlineInfo("CEM", "5Z", "CemAir", "South Africa", "ZA", "CemAir"),
    "FAJ": AirlineInfo("FAJ", "4Z", "Federal Airlines", "South Africa", "ZA", "Federal Airlines"),
    "FAD": AirlineInfo("FAD", "", "FlySafair", "South Africa", "ZA", "FlySafair"),
    "RWD": AirlineInfo("RWD", "WB", "RwandAir", "Rwanda", "RW", "RwandAir"),
    "QTR": AirlineInfo("QTR", "QR", "Qatar Airways", "Qatar", "QA", "Qatar Airways"),
    "UAE": AirlineInfo("UAE", "EK", "Emirates", "United Arab Emirates", "AE", "Emirates"),
    "ETD": AirlineInfo("ETD", "EY", "Etihad Airways", "United Arab Emirates", "AE", "Etihad Airways"),
    "GFA": AirlineInfo("GFA", "GF", "Gulf Air", "Bahrain", "BH", "Gulf Air"),
    "OMA": AirlineInfo("OMA", "WY", "Oman Air", "Oman", "OM", "Oman Air"),
    "KAC": AirlineInfo("KAC", "KU", "Kuwait Airways", "Kuwait", "KW", "Kuwait Airways"),
    "SVA": AirlineInfo("SVA", "SV", "Saudia", "Saudi Arabia", "SA", "Saudia"),
    "FDB": AirlineInfo("FDB", "FZ", "flydubai", "United Arab Emirates", "AE", "flydubai"),
    "ABY": AirlineInfo("ABY", "G9", "Air Arabia", "United Arab Emirates", "AE", "Air Arabia"),
    "MEA": AirlineInfo("MEA", "ME", "Middle East Airlines", "Lebanon", "LB", "Middle East Airlines"),
    "RJA": AirlineInfo("RJA", "RJ", "Royal Jordanian", "Jordan", "JO", "Royal Jordanian"),
    "IRA": AirlineInfo("IRA", "IR", "Iran Air", "Iran", "IR", "Iran Air"),
    "IRC": AirlineInfo("IRC", "EP", "Iran Aseman Airlines", "Iran", "IR", "Iran Aseman Airlines"),
    "IAW": AirlineInfo("IAW", "IA", "Iraqi Airways", "Iraq", "IQ", "Iraqi Airways"),
    "PIA": AirlineInfo("PIA", "PK", "Pakistan International Airlines", "Pakistan", "PK", "Pakistan International Airlines"),
    "AIC": AirlineInfo("AIC", "AI", "Air India", "India", "IN", "Air India"),
    "AXB": AirlineInfo("AXB", "IX", "Air India Express", "India", "IN", "Air India Express"),
    "IGO": AirlineInfo("IGO", "6E", "IndiGo", "India", "IN", "IndiGo"),
    "VTI": AirlineInfo("VTI", "UK", "Vistara", "India", "IN", "Vistara"),
    "ALK": AirlineInfo("ALK", "UL", "SriLankan Airlines", "Sri Lanka", "LK", "SriLankan Airlines"),
    "BBA": AirlineInfo("BBA", "BG", "Biman Bangladesh Airlines", "Bangladesh", "BD", "Biman Bangladesh Airlines"),
    "BBC": AirlineInfo("BBC", "BG", "Biman Bangladesh Airlines", "Bangladesh", "BD", "Biman Bangladesh Airlines"),
    "RNA": AirlineInfo("RNA", "RA", "Nepal Airlines", "Nepal", "NP", "Nepal Airlines"),
    "BTN": AirlineInfo("BTN", "KB", "Drukair", "Bhutan", "BT", "Drukair"),
    "CPA": AirlineInfo("CPA", "CX", "Cathay Pacific", "Hong Kong", "HK", "Cathay Pacific"),
    "HKE": AirlineInfo("HKE", "UO", "HK Express", "Hong Kong", "HK", "HK Express"),
    "CRK": AirlineInfo("CRK", "HX", "Hong Kong Airlines", "Hong Kong", "HK", "Hong Kong Airlines"),
    "CCA": AirlineInfo("CCA", "CA", "Air China", "China", "CN", "Air China"),
    "CES": AirlineInfo("CES", "MU", "China Eastern Airlines", "China", "CN", "China Eastern Airlines"),
    "CSN": AirlineInfo("CSN", "CZ", "China Southern Airlines", "China", "CN", "China Southern Airlines"),
    "CHH": AirlineInfo("CHH", "HU", "Hainan Airlines", "China", "CN", "Hainan Airlines"),
    "CXA": AirlineInfo("CXA", "MF", "XiamenAir", "China", "CN", "XiamenAir"),
    "CSZ": AirlineInfo("CSZ", "ZH", "Shenzhen Airlines", "China", "CN", "Shenzhen Airlines"),
    "CQH": AirlineInfo("CQH", "9C", "Spring Airlines", "China", "CN", "Spring Airlines"),
    "GCR": AirlineInfo("GCR", "GS", "Tianjin Airlines", "China", "CN", "Tianjin Airlines"),
    "HXA": AirlineInfo("HXA", "A6", "Air Travel / Hunan Airlines", "China", "CN", "Air Travel"),
    "ANA": AirlineInfo("ANA", "NH", "All Nippon Airways", "Japan", "JP", "All Nippon Airways"),
    "JAL": AirlineInfo("JAL", "JL", "Japan Airlines", "Japan", "JP", "Japan Airlines"),
    "APJ": AirlineInfo("APJ", "MM", "Peach Aviation", "Japan", "JP", "Peach Aviation"),
    "SJO": AirlineInfo("SJO", "GK", "Jetstar Japan", "Japan", "JP", "Jetstar Japan"),
    "SKY": AirlineInfo("SKY", "BC", "Skymark Airlines", "Japan", "JP", "Skymark Airlines"),
    "KAL": AirlineInfo("KAL", "KE", "Korean Air", "South Korea", "KR", "Korean Air"),
    "AAR": AirlineInfo("AAR", "OZ", "Asiana Airlines", "South Korea", "KR", "Asiana Airlines"),
    "JJA": AirlineInfo("JJA", "7C", "Jeju Air", "South Korea", "KR", "Jeju Air"),
    "TWB": AirlineInfo("TWB", "TW", "T'way Air", "South Korea", "KR", "Tway Air"),
    "EVA": AirlineInfo("EVA", "BR", "EVA Air", "Taiwan", "TW", "EVA Air"),
    "CAL": AirlineInfo("CAL", "CI", "China Airlines", "Taiwan", "TW", "China Airlines"),
    "TTW": AirlineInfo("TTW", "IT", "Tigerair Taiwan", "Taiwan", "TW", "Tigerair Taiwan"),
    "SIA": AirlineInfo("SIA", "SQ", "Singapore Airlines", "Singapore", "SG", "Singapore Airlines"),
    "SCO": AirlineInfo("SCO", "TR", "Scoot", "Singapore", "SG", "Scoot"),
    "MAS": AirlineInfo("MAS", "MH", "Malaysia Airlines", "Malaysia", "MY", "Malaysia Airlines"),
    "AXM": AirlineInfo("AXM", "AK", "AirAsia", "Malaysia", "MY", "AirAsia"),
    "XAX": AirlineInfo("XAX", "D7", "AirAsia X", "Malaysia", "MY", "AirAsia X"),
    "TGW": AirlineInfo("TGW", "TR", "Scoot", "Singapore", "SG", "Scoot"),
    "THA": AirlineInfo("THA", "TG", "Thai Airways", "Thailand", "TH", "Thai Airways"),
    "AIQ": AirlineInfo("AIQ", "FD", "Thai AirAsia", "Thailand", "TH", "Thai AirAsia"),
    "BKP": AirlineInfo("BKP", "PG", "Bangkok Airways", "Thailand", "TH", "Bangkok Airways"),
    "VJC": AirlineInfo("VJC", "VJ", "VietJet Air", "Vietnam", "VN", "VietJet Air"),
    "HVN": AirlineInfo("HVN", "VN", "Vietnam Airlines", "Vietnam", "VN", "Vietnam Airlines"),
    "PIC": AirlineInfo("PIC", "BL", "Pacific Airlines", "Vietnam", "VN", "Pacific Airlines"),
    "GIA": AirlineInfo("GIA", "GA", "Garuda Indonesia", "Indonesia", "ID", "Garuda Indonesia"),
    "LNI": AirlineInfo("LNI", "JT", "Lion Air", "Indonesia", "ID", "Lion Air"),
    "CTV": AirlineInfo("CTV", "QG", "Citilink", "Indonesia", "ID", "Citilink"),
    "BTK": AirlineInfo("BTK", "ID", "Batik Air", "Indonesia", "ID", "Batik Air"),
    "CEB": AirlineInfo("CEB", "5J", "Cebu Pacific", "Philippines", "PH", "Cebu Pacific"),
    "PAL": AirlineInfo("PAL", "PR", "Philippine Airlines", "Philippines", "PH", "Philippine Airlines"),
    "APG": AirlineInfo("APG", "2P", "PAL Express", "Philippines", "PH", "PAL Express"),
    "QFA": AirlineInfo("QFA", "QF", "Qantas", "Australia", "AU", "Qantas"),
    "VOZ": AirlineInfo("VOZ", "VA", "Virgin Australia", "Australia", "AU", "Virgin Australia"),
    "JST": AirlineInfo("JST", "JQ", "Jetstar", "Australia", "AU", "Jetstar"),
    "RXA": AirlineInfo("RXA", "ZL", "Rex Airlines", "Australia", "AU", "Rex Airlines"),
    "UTY": AirlineInfo("UTY", "QQ", "Alliance Airlines", "Australia", "AU", "Alliance Airlines"),
    "ANZ": AirlineInfo("ANZ", "NZ", "Air New Zealand", "New Zealand", "NZ", "Air New Zealand"),
    "FJI": AirlineInfo("FJI", "FJ", "Fiji Airways", "Fiji", "FJ", "Fiji Airways"),
    "THT": AirlineInfo("THT", "TN", "Air Tahiti Nui", "French Polynesia", "PF", "Air Tahiti Nui"),
    "UAL": AirlineInfo("UAL", "UA", "United Airlines", "United States", "US", "United Airlines"),
    "AAL": AirlineInfo("AAL", "AA", "American Airlines", "United States", "US", "American Airlines"),
    "DAL": AirlineInfo("DAL", "DL", "Delta Air Lines", "United States", "US", "Delta Air Lines"),
    "SWA": AirlineInfo("SWA", "WN", "Southwest Airlines", "United States", "US", "Southwest Airlines"),
    "ASA": AirlineInfo("ASA", "AS", "Alaska Airlines", "United States", "US", "Alaska Airlines"),
    "JBU": AirlineInfo("JBU", "B6", "JetBlue", "United States", "US", "JetBlue"),
    "FFT": AirlineInfo("FFT", "F9", "Frontier Airlines", "United States", "US", "Frontier Airlines"),
    "NKS": AirlineInfo("NKS", "NK", "Spirit Airlines", "United States", "US", "Spirit Airlines"),
    "AAY": AirlineInfo("AAY", "G4", "Allegiant Air", "United States", "US", "Allegiant Air"),
    "SCX": AirlineInfo("SCX", "SY", "Sun Country Airlines", "United States", "US", "Sun Country Airlines"),
    "HAL": AirlineInfo("HAL", "HA", "Hawaiian Airlines", "United States", "US", "Hawaiian Airlines"),
    "UPS": AirlineInfo("UPS", "5X", "UPS Airlines", "United States", "US", "UPS Airlines"),
    "FDX": AirlineInfo("FDX", "FX", "FedEx Express", "United States", "US", "FedEx Express"),
    "GTI": AirlineInfo("GTI", "5Y", "Atlas Air", "United States", "US", "Atlas Air"),
    "ABX": AirlineInfo("ABX", "GB", "ABX Air", "United States", "US", "ABX Air"),
    "ATI": AirlineInfo("ATI", "8C", "Air Transport International", "United States", "US", "Air Transport International"),
    "CKS": AirlineInfo("CKS", "K4", "Kalitta Air", "United States", "US", "Kalitta Air"),
    "PAC": AirlineInfo("PAC", "PO", "Polar Air Cargo", "United States", "US", "Polar Air Cargo"),
    "XAA": AirlineInfo("XAA", "", "Global Crossing Airlines / GlobalX", "United States", "US", "GlobalX"),
    "ACA": AirlineInfo("ACA", "AC", "Air Canada", "Canada", "CA", "Air Canada"),
    "ROU": AirlineInfo("ROU", "RV", "Air Canada Rouge", "Canada", "CA", "Air Canada Rouge"),
    "WJA": AirlineInfo("WJA", "WS", "WestJet", "Canada", "CA", "WestJet"),
    "TSC": AirlineInfo("TSC", "TS", "Air Transat", "Canada", "CA", "Air Transat"),
    "JZA": AirlineInfo("JZA", "QK", "Jazz Aviation", "Canada", "CA", "Jazz Aviation"),
    "CJT": AirlineInfo("CJT", "W8", "Cargojet", "Canada", "CA", "Cargojet"),
    "CMA": AirlineInfo("CMA", "9M", "Central Mountain Air", "Canada", "CA", "Central Mountain Air"),
    "NAL": AirlineInfo("NAL", "N5", "Nolinor Aviation", "Canada", "CA", "Nolinor Aviation"),
    "AMX": AirlineInfo("AMX", "AM", "Aeroméxico", "Mexico", "MX", "Aeroméxico"),
    "VOI": AirlineInfo("VOI", "Y4", "Volaris", "Mexico", "MX", "Volaris"),
    "VIV": AirlineInfo("VIV", "VB", "Viva Aerobus", "Mexico", "MX", "Viva Aerobus"),
    "CMP": AirlineInfo("CMP", "CM", "Copa Airlines", "Panama", "PA", "Copa Airlines"),
    "AVA": AirlineInfo("AVA", "AV", "Avianca", "Colombia", "CO", "Avianca"),
    "ARE": AirlineInfo("ARE", "P5", "AeroRepública / Wingo", "Colombia", "CO", "Wingo Aero Republica"),
    "LAN": AirlineInfo("LAN", "LA", "LATAM Airlines", "Chile", "CL", "LATAM Airlines"),
    "TAM": AirlineInfo("TAM", "JJ", "LATAM Brasil", "Brazil", "BR", "LATAM Brasil"),
    "GLO": AirlineInfo("GLO", "G3", "GOL Linhas Aéreas", "Brazil", "BR", "GOL Linhas Aéreas"),
    "AZU": AirlineInfo("AZU", "AD", "Azul Brazilian Airlines", "Brazil", "BR", "Azul Brazilian Airlines"),
    "ARG": AirlineInfo("ARG", "AR", "Aerolineas Argentinas", "Argentina", "AR", "Aerolineas Argentinas"),
    "SKU": AirlineInfo("SKU", "H2", "Sky Airline", "Chile", "CL", "Sky Airline"),
    "JAT": AirlineInfo("JAT", "JU", "Air Serbia", "Serbia", "RS", "Air Serbia"),
    "CTN": AirlineInfo("CTN", "OU", "Croatia Airlines", "Croatia", "HR", "Croatia Airlines"),
    "ROT": AirlineInfo("ROT", "RO", "TAROM", "Romania", "RO", "TAROM"),
    "BTI": AirlineInfo("BTI", "BT", "airBaltic", "Latvia", "LV", "airBaltic"),
    "WRC": AirlineInfo("WRC", "", "Windrose Airlines", "Ukraine", "UA", "Windrose Airlines"),
    "AFL": AirlineInfo("AFL", "SU", "Aeroflot", "Russia", "RU", "Aeroflot"),
    "SDM": AirlineInfo("SDM", "FV", "Rossiya Airlines", "Russia", "RU", "Rossiya Airlines"),
    "SBI": AirlineInfo("SBI", "S7", "S7 Airlines", "Russia", "RU", "S7 Airlines"),
    "SVR": AirlineInfo("SVR", "U6", "Ural Airlines", "Russia", "RU", "Ural Airlines"),
    "UZB": AirlineInfo("UZB", "HY", "Uzbekistan Airways", "Uzbekistan", "UZ", "Uzbekistan Airways"),
    "KZR": AirlineInfo("KZR", "KC", "Air Astana", "Kazakhstan", "KZ", "Air Astana"),
    "AHY": AirlineInfo("AHY", "J2", "Azerbaijan Airlines", "Azerbaijan", "AZ", "Azerbaijan Airlines"),
    "GEO": AirlineInfo("GEO", "A9", "Georgian Airways", "Georgia", "GE", "Georgian Airways"),
    "AZA": AirlineInfo("AZA", "AZ", "Alitalia (historical)", "Italy", "IT", "Alitalia (historical)"),
    "TRA": AirlineInfo("TRA", "HV", "Transavia", "Netherlands", "NL", "Transavia"),
    "TVF": AirlineInfo("TVF", "TO", "Transavia France", "France", "FR", "Transavia France"),
    "EXS": AirlineInfo("EXS", "LS", "Jet2.com", "United Kingdom", "GB", "Jet2.com"),
    "TOM": AirlineInfo("TOM", "BY", "TUI Airways", "United Kingdom", "GB", "TUI Airways"),
    "TUI": AirlineInfo("TUI", "X3", "TUI fly Deutschland", "Germany", "DE", "TUI fly Deutschland"),
    "JAF": AirlineInfo("JAF", "TB", "TUI fly Belgium", "Belgium", "BE", "TUI fly Belgium"),
    "TFL": AirlineInfo("TFL", "OR", "TUI fly Netherlands", "Netherlands", "NL", "TUI fly Netherlands"),
    "NAX": AirlineInfo("NAX", "DY", "Norwegian", "Norway", "NO", "Norwegian"),
    "NOZ": AirlineInfo("NOZ", "DY", "Norwegian Air Shuttle", "Norway", "NO", "Norwegian Air Shuttle"),
    "NSZ": AirlineInfo("NSZ", "D8", "Norwegian Air Sweden", "Sweden", "SE", "Norwegian Air Sweden"),
    "IBK": AirlineInfo("IBK", "D8", "Norwegian Air International", "Ireland", "IE", "Norwegian Air International"),
    "OCN": AirlineInfo("OCN", "4Y", "Discover Airlines", "Germany", "DE", "Discover Airlines"),
    "BEE": AirlineInfo("BEE", "BE", "Flybe (historical)", "United Kingdom", "GB", "Flybe (historical)"),
    "LOG": AirlineInfo("LOG", "LM", "Loganair", "United Kingdom", "GB", "Loganair"),
    "BCY": AirlineInfo("BCY", "CJ", "BA CityFlyer", "United Kingdom", "GB", "BA CityFlyer"),
    "EIN": AirlineInfo("EIN", "EI", "Aer Lingus", "Ireland", "IE", "Aer Lingus"),
    "WOW": AirlineInfo("WOW", "WW", "WOW air (historical)", "Iceland", "IS", "WOW air (historical)"),
    "DAT": AirlineInfo("DAT", "DX", "DAT Danish Air Transport", "Denmark", "DK", "DAT Danish Air Transport"),
    "DTR": AirlineInfo("DTR", "DX", "Danish Air Transport", "Denmark", "DK", "Danish Air Transport"),
    "SUS": AirlineInfo("SUS", "", "Sun-Air of Scandinavia", "Denmark", "DK", "Sun-Air"),
    "WAW": AirlineInfo("WAW", "WF", "Widerøe", "Norway", "NO", "Wideroe"),
    "SWE": AirlineInfo("SWE", "TF", "Braathens Regional Airlines", "Sweden", "SE", "Braathens Regional Airlines"),
    "LGL": AirlineInfo("LGL", "LG", "Luxair", "Luxembourg", "LU", "Luxair"),
    "SXS": AirlineInfo("SXS", "XQ", "SunExpress", "Turkey", "", "SunExpress"),
    "CAI": AirlineInfo("CAI", "XC", "Corendon Airlines", "Turkey", "", "Corendon Airlines"),
    "CXI": AirlineInfo("CXI", "XR", "Corendon Airlines Europe", "Malta", "MT", "Corendon Airlines Europe"),
    "AXY": AirlineInfo("AXY", "AX", "Air X Charter", "Malta", "MT", "Air X Charter"),
    "HFM": AirlineInfo("HFM", "5K", "Hi Fly Malta", "Malta", "MT", "Hi Fly Malta"),
    "HIF": AirlineInfo("HIF", "5K", "Hi Fly", "Portugal", "PT", "Hi Fly"),
    "FHY": AirlineInfo("FHY", "FH", "Freebird Airlines", "Turkey", "", "Freebird Airlines"),
    "VJT": AirlineInfo("VJT", "", "VistaJet", "Malta", "MT", "VistaJet"),
    "NJE": AirlineInfo("NJE", "", "NetJets Europe", "Portugal", "PT", "NetJets Europe"),
    "BDA": AirlineInfo("BDA", "5B", "TUS Airways", "Cyprus", "CY", "TUS Airways"),
    "CYP": AirlineInfo("CYP", "CY", "Cyprus Airways", "Cyprus", "CY", "Cyprus Airways"),
    "AIZ": AirlineInfo("AIZ", "IZ", "Arkia", "Israel", "IL", "Arkia"),
    "ISR": AirlineInfo("ISR", "6H", "Israir", "Israel", "IL", "Israir"),
    "AUI": AirlineInfo("AUI", "PS", "Ukraine International Airlines", "Ukraine", "UA", "Ukraine International Airlines"),
    "ENT": AirlineInfo("ENT", "E4", "Enter Air", "Poland", "PL", "Enter Air"),
    "FPO": AirlineInfo("FPO", "5O", "ASL Airlines France", "France", "FR", "ASL Airlines France"),
    "TAY": AirlineInfo("TAY", "3V", "ASL Airlines Belgium", "Belgium", "BE", "ASL Airlines Belgium"),
    "ABR": AirlineInfo("ABR", "AG", "ASL Airlines Ireland", "Ireland", "IE", "ASL Airlines Ireland"),
    "BCS": AirlineInfo("BCS", "QY", "European Air Transport Leipzig", "Germany", "DE", "European Air Transport Leipzig"),
    "BOX": AirlineInfo("BOX", "3S", "AeroLogic", "Germany", "DE", "AeroLogic"),
    "CLX": AirlineInfo("CLX", "CV", "Cargolux", "Luxembourg", "LU", "Cargolux"),
    "ICL": AirlineInfo("ICL", "5C", "Challenge Airlines IL", "Israel", "IL", "Challenge Airlines IL"),
    "AHK": AirlineInfo("AHK", "LD", "Air Hong Kong", "Hong Kong", "HK", "Air Hong Kong"),
    "EFA": AirlineInfo("EFA", "", "European Air Transport", "Germany", "DE", "European Air Transport"),
    "ATSA": AirlineInfo("ATSA", "", "Aero Transporte SA - ATSA", "Peru", "PE", "Aero Transporte SA - ATSA"),
    "BER": AirlineInfo("BER", "", "Bering Air", "United States", "US", "Bering Air"),
    "GUM": AirlineInfo("GUM", "", "Gum Air", "Suriname", "SR", "Gum Air"),
    "JON": AirlineInfo("JON", "", "Jonair", "Sweden", "SE", "Jonair"),
    "FLZ": AirlineInfo("FLZ", "", "Flightlink Limited", "Tanzania", "TZ", "Flightlink Limited"),
    "RUA": AirlineInfo("RUA", "", "Rise Air", "Canada", "CA", "Rise Air"),
    "LIA": AirlineInfo("LIA", "", "Air Liaison", "Canada", "CA", "Air Liaison"),
    "FPY": AirlineInfo("FPY", "", "Fly2Sky Airlines", "Bulgaria", "BG", "Fly2Sky Airlines"),
    "FRX": AirlineInfo("FRX", "", "Freebird Airlines Europe", "Malta", "MT", "Freebird Airlines Europe"),
    "BMS": AirlineInfo("BMS", "", "Bluebird Nordic", "Iceland", "IS", "Bluebird Nordic"),
}

# The workbook supplies broad ICAO coverage. Hand-verified entries above win
# where a current brand/livery name differs from the source catalog.
_VERIFIED_AIRLINE_MAP = AIRLINE_MAP
AIRLINE_MAP = {**_VERIFIED_AIRLINE_MAP, **_WORKBOOK_AIRLINE_MAP}
for _code, _workbook_info in _WORKBOOK_LIVERY_OVERRIDES.items():
    _verified = _VERIFIED_AIRLINE_MAP.get(_code)
    if _verified:
        AIRLINE_MAP[_code] = AirlineInfo(_verified.icao, _verified.iata, _verified.name,
            _verified.country, _verified.country_code, _workbook_info.livery_name)
    else:
        AIRLINE_MAP[_code] = _workbook_info

# Complete blank workbook ISO codes from verified entries for the same country.
# This keeps country text, flag and statistics on one normalized identity.
_COUNTRY_CODE_BY_NAME = {
    info.country.strip().casefold(): info.country_code.strip().upper()
    for info in AIRLINE_MAP.values() if info.country and info.country_code
}
AIRLINE_MAP = {
    code: (info if info.country_code else AirlineInfo(
        info.icao, info.iata, info.name, info.country,
        _COUNTRY_CODE_BY_NAME.get(info.country.strip().casefold(), ""), info.livery_name,
    ))
    for code, info in AIRLINE_MAP.items()
}


def extract_airline_icao(callsign: str | None) -> str:
    """Return a mapped 3-letter ICAO airline prefix, else an empty string."""
    value = "".join((callsign or "").strip().upper().split())
    # Swiss registrations are also transmitted without their hyphen (HB-TDL).
    # Their first three letters can collide with real operator designators.
    if re.fullmatch(r"HB-?[A-Z]{3}", value):
        return ""
    if len(value) < 3:
        return ""
    prefix = value[:3]
    if not prefix.isalpha():
        return ""
    return prefix if prefix in AIRLINE_MAP else ""


def airline_from_callsign(callsign: str | None) -> AirlineInfo | None:
    code = extract_airline_icao(callsign)
    return AIRLINE_MAP.get(code) if code else None


def airline_from_registration(registration: str | None) -> AirlineInfo | None:
    """Return an operating airline override for a known aircraft registration.

    Registration takes precedence over the callsign for livery/operator identity.
    This is primarily used for wet-lease flights where, for example, a Helvetic
    aircraft operates a SWISS-marketed SWR callsign while retaining Helvetic livery.
    """
    from .operator_overrides import operator_from_registration
    override = operator_from_registration(registration)
    if override is None:
        return None
    return AirlineInfo(
        override.icao, override.iata, override.name, override.country,
        override.country_code, override.livery_name,
    )


def resolve_airline_identity(callsign: str | None, registration: str | None = None) -> AirlineInfo | None:
    """Resolve the displayed/livery airline, preferring aircraft operator data."""
    operator = airline_from_registration(registration)
    if operator is not None:
        return operator
    normalize = lambda value: re.sub(r"[^A-Z0-9]", "", (value or "").upper())
    if normalize(registration) and normalize(callsign) == normalize(registration):
        return None
    return airline_from_callsign(callsign)


def planeslate_airline_name(callsign: str | None, fallback: str = "Unknown Airline", registration: str | None = None) -> str:
    info = resolve_airline_identity(callsign, registration)
    return info.livery_name if info else fallback


def enrich_airline_identity(snapshot, root=None) -> None:
    """Apply current operator overrides and airline mappings to a snapshot.

    This deliberately runs after provider/cache retrieval as well. Registration
    overrides are evaluated first, so wet-lease aircraft keep their actual
    operating/livery airline even when their flight uses another airline's callsign.
    """
    for aircraft in getattr(snapshot, "aircraft", []):
        callsign_info = airline_from_callsign(getattr(aircraft, "callsign", ""))
        info = resolve_airline_identity(
            getattr(aircraft, "callsign", ""),
            getattr(aircraft, "registration", ""),
        )
        if info is None:
            from .livery_assignment import apply_operating_livery_assignment
            apply_operating_livery_assignment(aircraft, root)
            continue
        if not isinstance(getattr(aircraft, "metadata", None), dict):
            aircraft.metadata = {}
        if callsign_info is not None:
            aircraft.metadata["callsign_airline"] = callsign_info.livery_name
        aircraft.metadata["operator_override"] = bool(
            airline_from_registration(getattr(aircraft, "registration", ""))
        )
        aircraft.airline = info.livery_name
        aircraft.airline_country = info.country
        aircraft.country_code = info.country_code
        from .livery_assignment import apply_operating_livery_assignment
        apply_operating_livery_assignment(aircraft, root)

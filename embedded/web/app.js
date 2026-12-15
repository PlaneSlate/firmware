'use strict';
const $ = id => document.getElementById(id);
let current, zones = [], busy = false, timer, firmwareBusy = false, placeRequest=0, placeAbort, timezoneManual=false;
let firmwarePreferenceSaving=false;
let privateLiveryUploading=false;
let savedSignature=null, saveUncertain=false;
const translations = {
"Private liveries":"Private Liveries",
"Add artwork for one registration. It stays on this device and survives content updates. Manual SD-card copying remains available.":"Ein Bild für eine Registrierung hinzufügen. Es bleibt auf diesem Gerät und bei Content-Updates erhalten. Manuelles Kopieren auf die SD-Karte bleibt möglich.",
"Upload a private livery":"Private Livery hochladen",
"Find an aircraft type":"Flugzeugtyp suchen",
"ICAO code or aircraft name":"ICAO-Code oder Flugzeugname",
"Aircraft type (ICAO)":"Flugzeugtyp (ICAO)",
"Aircraft type suggestions":"Vorschläge für Flugzeugtypen",
"Choose an aircraft type from the ICAO list":"Flugzeugtyp aus der ICAO-Liste auswählen",
"Registration":"Registrierung",
"Use the type and registration shown by PlaneSlate. Hyphens and plus signs are significant.":"Typ und Registrierung wie auf PlaneSlate verwenden. Bindestriche und Pluszeichen sind wichtig.",
"Livery PNG":"Livery-PNG",
"The image is prepared in your browser, resized to at most 2048 pixels, and uploaded only to your PlaneSlate.":"Das Bild wird im Browser vorbereitet, auf maximal 2048 Pixel verkleinert und nur auf dein PlaneSlate übertragen.",
"Private livery preview":"Vorschau der privaten Livery",
"SD filename:":"SD-Dateiname:",
"Replace existing livery":"Vorhandene Livery ersetzen",
"Upload private livery":"Private Livery hochladen",
"Cancel upload":"Upload abbrechen",
"Enter a valid registration (letters, digits, hyphens or plus signs).":"Gültige Registrierung eingeben (Buchstaben, Zahlen, Bindestriche oder Pluszeichen).",
"Choose a PNG file up to 16 MB.":"PNG-Datei mit höchstens 16 MB auswählen.",
"PNG dimensions are too large.":"Die PNG-Abmessungen sind zu gross.",
"Cannot read this PNG. Choose another image.":"Dieses PNG kann nicht gelesen werden. Bitte anderes Bild wählen.",
"Prepared PNG exceeds the 4 MB limit.":"Das vorbereitete PNG überschreitet die Grenze von 4 MB.",
"Preparing private livery…":"Private Livery wird vorbereitet…",
"Uploading private livery…":"Private Livery wird hochgeladen…",
"Checking and saving private livery…":"Private Livery wird geprüft und gespeichert…",
"Private livery saved. Artwork refreshes automatically.":"Private Livery gespeichert. Die Anzeige wird automatisch aktualisiert.",
"Private livery replaced. Artwork refreshes automatically.":"Private Livery ersetzt. Die Anzeige wird automatisch aktualisiert.",
"Upload cancelled. Existing artwork is unchanged.":"Upload abgebrochen. Das bisherige Bild bleibt erhalten.",
"Private livery already exists. Select Replace existing livery":"Private Livery ist bereits vorhanden. Bitte „Vorhandene Livery ersetzen“ auswählen.",
"Private livery upload expired":"Der private Livery-Upload ist abgelaufen.",
"PNG is damaged, unsupported or fully transparent":"PNG ist beschädigt, nicht unterstützt oder vollständig transparent.",
"SD card unavailable":"SD-Karte nicht verfügbar",
"Cannot write private livery. Check SD card space":"Private Livery kann nicht gespeichert werden. Freien SD-Speicher prüfen.",
"Filename confirmation did not match.":"Die bestätigte Datei passt nicht zur Auswahl.",
"Upload stopped. Check the saved livery before retrying.":"Upload beendet. Prüfe vor einem neuen Versuch, ob die Livery gespeichert wurde.",
"A private livery upload is already running":"Ein privater Livery-Upload läuft bereits.",
"Cannot create private livery folder":"Der Ordner für private Liveries kann nicht angelegt werden.",
"Private livery upload incomplete":"Der private Livery-Upload ist unvollständig.",
"Private livery write failed":"Die private Livery konnte nicht geschrieben werden.",
"Private livery sync failed":"Die private Livery konnte nicht dauerhaft gespeichert werden.",
"Private livery activation failed":"Die private Livery konnte nicht aktiviert werden.",
"Cannot preserve previous private livery":"Die bisherige private Livery kann nicht gesichert werden.",
"Cannot recover previous private livery":"Die bisherige private Livery kann nicht wiederhergestellt werden.",
"Private livery upload unavailable":"Der private Livery-Upload ist nicht verfügbar.",
"Aircraft type list unavailable":"Die Liste der Flugzeugtypen ist nicht verfügbar.",
"Cannot verify PNG. Use a smaller valid PNG":"PNG kann nicht geprüft werden. Bitte eine kleinere, gültige PNG-Datei verwenden.",
"The PNG contains no visible artwork":"Das PNG enthält kein sichtbares Bild.",
"Enable altitude filter":"Höhenfilter aktivieren",
"Minimum altitude":"Minimale Höhe",
"Maximum altitude":"Maximale Höhe",
"Applies to live aircraft. Aircraft with unknown altitude are hidden when enabled.":"Gilt für Live-Ansichten. Bei aktivem Filter werden Flugzeuge ohne Höhenangabe ausgeblendet.",
"Minimum altitude must not exceed maximum altitude.":"Die minimale Höhe darf die maximale Höhe nicht überschreiten.",
"Display theme":"Display-Design",
"Theme":"Design",
"Dark (default)":"Dunkel (Standard)",
"Light":"Hell",
"Applies to all device screens. Layouts stay the same.":"Gilt für alle Geräteansichten. Die Layouts bleiben gleich.",
"Aircraft nearby":"Flugzeuge in der Nähe",
"Enable Aircraft nearby":"Flugzeuge in der Nähe aktivieren",
"Sort the current local traffic by distance, altitude or ground speed. Statistics opens this list even when it is not selected as a main screen.":"Aktuellen lokalen Verkehr nach Entfernung, Höhe oder Geschwindigkeit sortieren. Die Statistik öffnet diese Liste auch, wenn sie nicht als Hauptansicht ausgewählt ist.",
"Open from Aircraft Today in Statistics.":"Über Flugzeuge heute in der Statistik öffnen.",
"Top Airline logo":"Logo bei Top Airline",
"Show logos in statistics":"Logos in den Statistiken anzeigen",
"Tail logo":"Tail-Logo",
"Standard airline logo":"Normales Airline-Logo",
"Logo images are supplied by Liveries & Catalogs. Missing images leave the airline name visible.":"Logo-Bilder werden mit Liveries & Catalogs geliefert. Fehlt ein Bild, bleibt der Airline-Name sichtbar.",
"Brightness and Screen Orientation":"Helligkeit und Bildschirmausrichtung",
"Timeline":"Verlauf",
"Sky View range":"Sky-View-Reichweite",
"Maximum distance (km)":"Maximale Entfernung (km)",
"Custom":"Benutzerdefiniert",
"Matching aircraft are preferred; other aircraft remain available.":"Passende Flugzeuge werden bevorzugt; andere bleiben verfügbar.",
"Viewing Direction":"Blickrichtung",
"Horizontal Field of View":"Horizontales Sichtfeld",
"Allow Interactive Panorama":"Interaktives Panorama erlauben",
"Show compass scale":"Kompassskala anzeigen",
"Show elevation guides":"Höhenwinkellinien anzeigen",
"Show aircraft labels":"Flugzeugbeschriftungen anzeigen",
"Enable Sky View":"Sky View aktivieren",
"Include in automatic rotation":"Beim automatischen Wechsel anzeigen",
"Screen duration (seconds)":"Anzeigedauer (Sekunden)",
"Enable Weather Screen":"Wetteransicht aktivieren",
"Weather update interval (minutes)":"Wetter aktualisieren alle (Minuten)",
"Show location coordinates":"Standortkoordinaten anzeigen",
"Show hourly forecast":"Stündliche Vorhersage anzeigen",
"Show Sun information":"Sonnenzeiten anzeigen",
"History retention (days)":"Verlauf speichern (Tage)",
"Exclude Nearest Airport from Top Destination":"Nächsten Flughafen bei Top-Ziel ausschließen",
"Show Aircraft Labels":"Flugzeugbeschriftungen anzeigen",
"Show Altitude in Labels":"Höhe in Beschriftungen anzeigen",

"Show Airport Symbols":"Flughafensymbole anzeigen",
"Show Rain Radar":"Regenradar anzeigen",
"Recent precipitation over the local aircraft map. Requires internet access. Coverage varies by location.":"Zeigt aktuellen Niederschlag auf der lokalen Flugradarkarte. Benötigt Internetzugang. Die Abdeckung variiert je nach Standort.",
"Weather data by RainViewer":"Wetterdaten von RainViewer",
"Airport categories":"Flughafenkategorien",
"Large airports":"Große Flughäfen",
"Medium airports":"Mittlere Flughäfen",
"Small airfields":"Kleine Flugplätze",
"Heliports":"Heliports",
"Seaplane bases":"Wasserflugplätze",
"Balloonports":"Ballonstartplätze",
"Closed airports":"Geschlossene Flughäfen",
"Choose which airport symbols appear on the radar. Your selection is kept when airport symbols are turned off.":"Wähle die Flughafensymbole auf dem Radar. Deine Auswahl bleibt beim Ausschalten der Flughafensymbole erhalten.",
  "Aircraft silhouettes":"Flugzeugsilhouetten",
  "Classic aircraft symbol":"Klassisches Flugzeugsymbol",
  "ICAO-specific silhouettes when available; otherwise aircraft categories.":"ICAO-spezifische Silhouetten, sofern vorhanden; sonst Flugzeugkategorien.",
  "Night Mode":"Nachtmodus",
  "Enable Night Mode":"Nachtmodus aktivieren",
  "Start time":"Startzeit",
  "End time":"Endzeit",
  "Night behavior":"Verhalten nachts",
  "Dim display":"Display dimmen",
  "Display sleep":"Display ausschalten",
  "Clock only":"Nur Uhr",
  "Night brightness (%)":"Nachthelligkeit (%)",
  "Uses the device timezone and daylight saving time. Start and end must differ. Without a valid time, the normal display stays active.":"Verwendet die Gerätezeitzone und Sommer-/Winterzeit. Start und Ende müssen verschieden sein. Ohne gültige Uhrzeit bleibt die normale Anzeige aktiv.",
  "Tracking and Wi-Fi stay active. Touch wakes Display sleep for 30 seconds. Tap Clock only for a ten-second return to the previous display. Daytime brightness is preserved.":"Flugverfolgung und WLAN bleiben aktiv. Touch weckt das ausgeschaltete Display für 30 Sekunden. Tippen auf Nur Uhr zeigt die vorherige Anzeige für zehn Sekunden. Die Tageshelligkeit bleibt gespeichert.",
  "An existing permanent clock stays active during the temporary return.":"Ein bereits aktivierter dauerhafter Uhrmodus bleibt bei der vorübergehenden Rückkehr aktiv.",
  "Check night mode times, behavior and brightness. Start and end must differ.":"Bitte Nachtzeiten, Verhalten und Helligkeit prüfen. Start und Ende müssen verschieden sein.",
  "Clock":"Uhr",
  "Include Clock in rotation":"Uhr in Rotation aufnehmen",
  "Clock display time (seconds)":"Uhr-Anzeigedauer (Sekunden)",
  "Clock design":"Uhrendesign",
  "Split-Flap":"Split-Flap",
  "Digital":"Digital",
  "Analog":"Analog",
  "Digital":"Digital",
  "Digital · Pure":"Digital · Pure",
  "Analog · Pilot":"Analog · Pilot",
  "Analog":"Analog",
  "Permanent clock mode":"Dauerhafter Uhrmodus",
  "24-hour format":"24-Stunden-Format",
  "Show date":"Datum anzeigen",
  "Show weekday":"Wochentag anzeigen",
  "Show seconds":"Sekunden anzeigen",
  "Double-tap the page dots for a ten-second clock. Tap the clock to return to the previous screen. Uses your local timezone.":"Doppeltippen auf die Seitenpunkte zeigt die Uhr für zehn Sekunden. Tippen auf die Uhr kehrt zum vorherigen Screen zurück. Verwendet deine lokale Zeitzone.",
  "Tracking map":"Tracking-Karte",
  "Tracking map radius (km)":"Tracking-Kartenradius (km)",
  "Show other aircraft":"Andere Flugzeuge anzeigen",
  "Centered on the tracked aircraft. Independent of your home radar radius.":"Auf das verfolgte Flugzeug zentriert. Unabhängig vom Radius deines Heimradars.",
  "Custom Interests":"Eigene Interessen",
  "Screen":"Bildschirm",
  "OpenStreetMap stays the default. CARTO needs your own provider key; without it PlaneSlate uses OSM.":"OpenStreetMap bleibt Standard. CARTO benötigt deinen eigenen API-Schlüssel; ohne ihn verwendet PlaneSlate OSM.",
"Searching places…":"Orte werden gesucht…",
"Online results · OpenStreetMap / Photon. Please confirm the suggested timezone.":"Online-Treffer · OpenStreetMap / Photon. Bitte vorgeschlagene Zeitzone prüfen.",
"Offline results · Search by place, airport name, IATA or ICAO code.":"Offline-Treffer · Nach Ort, Flughafenname, IATA oder ICAO suchen.",
"Live display preview":"Live-Display-Vorschau",
"Today over …":"Heute über …",
"Download today’s highlights as a PNG poster.":"Lade die heutigen Highlights als PNG-Poster herunter.",
"Download poster":"Poster herunterladen",
"Preparing poster…":"Poster wird erstellt …",
"No daily highlights available yet.":"Es sind noch keine Tageshighlights verfügbar.",
"Poster unavailable.":"Poster nicht verfügbar.",
"Closest observed distance":"Kleinster beobachteter Abstand",
"Rare Visitor":"Seltener Gast",
"Closest Flyby":"Nächster Vorbeiflug",
"Close Flyby":"Naher Vorbeiflug",
"See the screen currently shown on your PlaneSlate. Download a PNG at the original display resolution.":"Zeigt den aktuellen Bildschirm deines PlaneSlate. Lade ein PNG in der Originalauflösung herunter.",
"Refresh preview":"Vorschau aktualisieren",
"Download PNG":"PNG herunterladen",
"Live preview (every 10 seconds)":"Live-Vorschau (alle 10 Sekunden)",
"Click Refresh preview to capture the current screen.":"Klicke auf Vorschau aktualisieren, um den aktuellen Bildschirm aufzunehmen.",
"Capturing display…":"Bildschirm wird aufgenommen…",
"Preview paused during installation.":"Vorschau während der Installation pausiert.",
"Display preview unavailable.":"Display-Vorschau nicht verfügbar.",
"Preview updated":"Vorschau aktualisiert",
"Wait before refreshing the preview.":"Warte kurz, bevor du die Vorschau aktualisierst.",
"Could not download PNG.":"PNG konnte nicht heruntergeladen werden.",
"Connection interrupted. Reconnecting to update status…":"Verbindung unterbrochen. Update-Status wird erneut abgefragt…",
"Verifying files…":"Dateien werden geprüft…",
"Activating files…":"Dateien werden aktiviert…",
"Location":"Standort",
"Display":"Anzeige",
"System":"System",
"Aircraft Selection":"Flugzeugauswahl",
"General Display":"Allgemeine Anzeige",
"Aircraft trails":"Flugspuren",
"Show Runways when Zoomed In":"Pisten beim Hineinzoomen anzeigen",
"Predict Radar Movement":"Radar-Bewegung vorhersagen",
"A small hollow dot marks estimated aircraft positions.":"Ein kleiner Ring kennzeichnet geschätzte Flugzeugpositionen.",
"Show Aircraft Trails":"Flugspuren anzeigen",
"Altitude-based Trail Colors":"Flugspuren nach Höhe einfärben",
"Radar: observed positions from the last five minutes, without fading. Track a Flight: up to 60 minutes.":"Radar: beobachtete Positionen der letzten fünf Minuten, ohne Verblassen. Track a Flight: bis zu 60 Minuten.",
"Appearance":"Darstellung",
"Screen Rotation":"Screenwechsel",
"Local access":"Lokaler Zugriff",
"Local WebUI":"Lokale WebUI",
"IP address":"IP-Adresse",
"Copy":"Kopieren",
"Copy Local WebUI URL":"Lokale WebUI-Adresse kopieren",
"Copy permanent NFC URL":"Dauerhafte NFC-Adresse kopieren",
"Copy IP URL":"IP-Adresse kopieren",
"Address copied.":"Adresse kopiert.",
"Copy unavailable. Select the address and copy it manually.":"Kopieren nicht verfügbar. Adresse markieren und manuell kopieren.",
"Device information":"Geräteinformationen",
"Product":"Produkt",
"Settings":"Einstellungen",
"Unsaved changes":"Ungespeicherte Änderungen",
"Saving settings…":"Einstellungen werden gespeichert…",
"Save not confirmed. Your changes are kept.":"Speichern nicht bestätigt. Deine Änderungen bleiben erhalten.",
"Save not confirmed. Your changes are kept. Reconnect and save again.":"Speichern nicht bestätigt. Deine Änderungen bleiben erhalten. Verbindung wiederherstellen und erneut speichern.",
"No shared content version recorded.":"Noch keine gemeinsame Content-Version gespeichert.",
"Map style":"Kartenstil",
"OpenStreetMap (default)":"OpenStreetMap (Standard)",
"OpenStreetMap stays the default. CARTO and Stadia need your own provider key; without it PlaneSlate uses OSM.":"OpenStreetMap bleibt Standard. CARTO benötigt deinen eigenen Key; ohne Key verwendet PlaneSlate OSM.",
"Your CARTO Basemaps API key":"Dein CARTO-Basemaps-API-Key",
"Saved locally in device flash and retained after restart. Leave blank to keep the saved key. Use the local WebUI only on trusted Wi-Fi.":"Lokal im Geräte-Flash gespeichert und nach Neustarts verfügbar. Leer lassen, um den gespeicherten Key zu behalten. Verwende die lokale WebUI nur in einem vertrauenswürdigen WLAN.",
"Remove saved CARTO key when saving":"Gespeicherten CARTO-Key beim Speichern entfernen",
"Get your own CARTO key":"Eigenen CARTO-Key anfordern",
"CARTO terms":"CARTO-Bedingungen",
"Preview selected map":"Gewählte Karte ansehen",
"Map preview":"Kartenvorschau",
"CARTO key saved on this device.":"CARTO-Key auf diesem Gerät gespeichert.",
"No active CARTO key. CARTO selections use OSM.":"Kein aktiver CARTO-Key. CARTO-Auswahl verwendet OSM.",
"Enter your CARTO key to preview this style.":"Gib deinen CARTO-Key ein, um diesen Stil anzusehen.",
"Loading map preview…":"Kartenvorschau wird geladen…",
"Your Stadia Maps API key":"Dein Stadia-Maps-API-Schlüssel",
"Remove saved Stadia key when saving":"Gespeicherten Stadia-Schlüssel beim Speichern entfernen",
"Get your own Stadia key":"Eigenen Stadia-Schlüssel anfordern",
"Stadia key saved on this device.":"Stadia-Schlüssel auf diesem Gerät gespeichert.",
"No active Stadia key. Stadia selections use OSM.":"Kein Stadia-Schlüssel gespeichert. Stadia-Auswahl verwendet OSM.",
"Enter your Stadia key to preview this style.":"Gib deinen Stadia-Schlüssel für die Vorschau ein.",
"Stadia unavailable; showing OSM.":"Stadia nicht verfügbar; OSM wird angezeigt.",
"CARTO unavailable; showing OSM.":"CARTO nicht verfügbar; OSM wird angezeigt.",
"Map tile request failed":"Kartenabruf fehlgeschlagen",
"Map connection or browser access failed":"Kartenverbindung oder Browserzugriff fehlgeschlagen",
"Tile cannot be cached":"Kartenantwort erlaubt keine Zwischenspeicherung",
"Expired tile":"Kartenantwort bereits abgelaufen",
"Invalid tile":"Ungültiges Kartenbild",
"CARTO incomplete response":"CARTO-Antwort unvollständig",
"CARTO PNG decode failed":"CARTO-PNG konnte nicht gelesen werden",
"CARTO response freshness rejected":"CARTO-Antwort wegen Cache-Gültigkeit abgelehnt",
"Map preview unavailable.":"Kartenvorschau nicht verfügbar.",

"Liveries & Catalogs":"Liveries & Kataloge",
"Update Liveries & Catalogs":"Liveries & Kataloge aktualisieren",
"Update Liveries and Catalogs automatically":"Liveries und Kataloge automatisch aktualisieren",
"Liveries, aircraft, airlines and registration mappings are updated together on your SD card. Firmware updates remain separate.":"Liveries, Flugzeugtypen, Airlines und Registration-Zuordnungen werden gemeinsam auf der SD-Karte aktualisiert. Firmwareupdates bleiben separat.",
"Detailed changes unavailable for the installed version.":"Für die installierte Version sind keine genauen Änderungszahlen verfügbar.",
"Registrations":"Registrierungen",
"Logos":"Logos",
"Liveries":"Liveries",
"new":"neu",
"changed":"geändert",
"removed":"entfernt",
"Automatic updates":"Automatische Updates",
"Check for firmware updates automatically":"Automatisch nach Firmware-Updates suchen",
"Checks once a week when online. Installation starts only when you confirm it.":"Prüft bei bestehender Verbindung einmal pro Woche. Die Installation startet nach deiner Bestätigung.",
"Firmware preference saved.":"Firmware-Einstellung gespeichert.",
"Could not save the firmware preference.":"Die Firmware-Einstellung konnte nicht gespeichert werden.",
"Update Catalogs automatically":"Kataloge automatisch aktualisieren",
"Update Liveries and Logos automatically":"Liveries und Logos automatisch aktualisieren",
"Checks once a day while online with an SD card. Firmware updates remain manual.":"Prüft täglich bei bestehender Verbindung und eingelegter SD-Karte. Firmwareupdates bleiben manuell.",
"Last successful update:":"Letzte erfolgreiche Aktualisierung:",
"All updates":"Alle Updates",
"Update All":"Alles aktualisieren",
"Updating":"Aktualisierung läuft",
"All updates completed.":"Alle Updates abgeschlossen.",
"Update stopped. Previous verified data is retained; check the component status.":"Aktualisierung gestoppt. Bisherige geprüfte Daten bleiben erhalten; bitte den Komponentenstatus prüfen.",
"Updates Liveries and Logos, then Catalogs, then Firmware. A firmware update restarts the device. Downloads continue even if this page is closed.":"Aktualisiert Liveries und Logos, dann Kataloge, dann Firmware. Ein Firmwareupdate startet das Gerät neu. Downloads laufen auch bei geschlossener Seite weiter.",

"Catalog & Mappings":"Kataloge & Zuordnungen",
"Liveries & Logos":"Liveries & Logos",
"Update Catalogs":"Kataloge aktualisieren",
"Airlines, aircraft, registration assignments and Special Aircraft are stored locally on your SD card. Catalog updates do not download livery images.":"Airlines, Flugzeugtypen, Registration-Zuordnungen und Special Aircraft werden lokal auf der SD-Karte gespeichert. Katalogupdates laden keine Livery-Bilder herunter.",
"Catalog successfully installed.":"Katalog erfolgreich installiert.",
"Installing catalog update…":"Katalogupdate wird installiert…",
"Device":"Gerät",
"Aircraft":"Flugzeuge",
"Connection":"Verbindung",
"Updates & status":"Updates & Status",
"Display & mode":"Display & Modus",
"Mode":"Modus",
"Local":"Lokal",
"Track a Flight":"Flug verfolgen",
"Flight number":"Flugnummer",
"Track a flight by its flight number or callsign.":"Flug über Flugnummer oder Rufzeichen verfolgen.",
"Units":"Einheiten",
"Temperature":"Temperatur",
"Metric · km, m":"Metrisch · km, m",
"Imperial · mi, ft":"Imperial · mi, ft",
"Speed":"Geschwindigkeit",
"Knots · kt":"Knoten · kt",
"System units · km/h or mph":"Systemeinheiten · km/h oder mph",
"Brightness (%)":"Helligkeit (%)",
"Screen Orientation":"Bildschirmausrichtung",
"Auto Rotate":"Automatischer Wechsel",
"Choose your local screens for swiping and automatic rotation. Display times apply to automatic rotation.":"Wähle die lokalen Ansichten zum Wischen und für den automatischen Wechsel. Die Anzeigedauer gilt beim automatischen Wechsel.",
"Seconds":"Sekunden",
"Radar":"Radar",
"Statistics":"Statistik",
"Flight":"Flug",
"Track":"Flugkarte",
"Destination Weather":"Wetter am Ziel",
"Route":"Route",
"Destination Weather rotates once the destination airport is known.":"Das Zielwetter wird in die Rotation aufgenommen, sobald der Zielflughafen bekannt ist.",
"Save settings":"Einstellungen speichern",
"Choose at least one screen for each mode.":"Mindestens einen Screen pro Modus auswählen.",
"Enter a flight number for Track a Flight.":"Bitte eine Flugnummer zum Verfolgen eingeben.",

  "Prefer my interests":"Meine Interessen bevorzugen",
  "Show Special Aircraft highlights":"Besondere Flugzeuge hervorheben",
  "Special Aircraft priority":"Priorität besonderer Flugzeuge",
  "Off":"Aus",
  "Low":"Niedrig",
  "Medium":"Mittel",
  "High":"Hoch",
  "Highlighting and priority are independent. Interesting selection gives fresh Special Aircraft a bounded bonus and keeps other traffic available. Manual selection takes priority.":"Hervorhebung und Priorität sind unabhängig. Die interessante Auswahl gibt aktuell beobachteten besonderen Flugzeugen einen begrenzten Bonus; andere Flugzeuge bleiben verfügbar. Manuelle Auswahl hat Vorrang.",
  "My interests":"Meine Interessen",
  "Look Outside selection":"Look Outside Auswahl",
  "Interesting and Look Outside use the same interests. Matching aircraft are preferred; other aircraft remain available.":"Interessant und Look Outside verwenden dieselben Interessen. Passende Flugzeuge werden bevorzugt; andere bleiben verfügbar.",
  "Configure your interests once. Interesting prefers matches; Look Outside Custom selection only shows matches.":"Lege deine Interessen einmal fest. Interessant bevorzugt Treffer; Look Outside Eigene Auswahl zeigt ausschließlich Treffer.",
  "Without interests, Interesting still shows aircraft. Look Outside Custom selection shows no hints.":"Ohne Interessen zeigt Interessant weiterhin Flugzeuge. Look Outside Eigene Auswahl zeigt keine Hinweise.",

  "Look Outside interests":"Look Outside Interessen",
  "All nearby aircraft":"Alle nahen Flugzeuge",
  "Custom selection":"Eigene Auswahl",
  "Choose one or more interests. Choices within a field use OR; filled fields use AND. Empty fields do not restrict the selection.":"Wähle ein oder mehrere Interessen. Innerhalb eines Feldes gilt ODER; zwischen ausgefüllten Feldern gilt UND. Leere Felder schränken die Auswahl nicht ein.",
  "Helicopters":"Hubschrauber",
  "Hot air balloons":"Heißluftballons",
  "How are categories defined?":"Wie sind die Kategorien definiert?",
  "Categories are curated PlaneSlate type lists. They do not describe the current mission or how rare an aircraft is.":"Kategorien sind von PlaneSlate gepflegte Typenlisten. Sie beschreiben weder den aktuellen Einsatz noch die Seltenheit eines Flugzeugs.",
  "Specific aircraft types":"Einzelne Flugzeugtypen",
  "All variants (families)":"Alle Varianten (Familien)",
  "Categories":"Kategorien",
  "Large aircraft":"Große Flugzeuge",
  "Business jets":"Businessjets",
  "Historic & special types":"Historische & besondere Typen",
  "Categories use aircraft type lists. Unknown types only match a selected airline.":"Kategorien verwenden Typenlisten. Unbekannte Typen passen nur über eine ausgewählte Airline.",
  "Choose favorites":"Favoriten auswählen",
  "Search the offline catalog. Select up to 64 airlines, 64 types and 16 families.":"Offline-Katalog durchsuchen. Bis zu 64 Airlines, 64 Typen und 16 Familien auswählen.",
  "Retry catalog":"Katalog erneut laden",
  "Airlines":"Airlines",
  "Aircraft types":"Flugzeugtypen",
  "Aircraft families":"Flugzeugfamilien",
  "Name, ICAO, IATA or country…":"Name, ICAO, IATA oder Land…",
  "Model, manufacturer or ICAO…":"Modell, Hersteller oder ICAO…",
  "No matches. Try another name or code.":"Keine Treffer. Anderen Namen oder Code versuchen.",
  "Type to search. Up to 20 matches are shown.":"Suchbegriff eingeben. Bis zu 20 Treffer werden angezeigt.",
  "Loading offline catalog…":"Offline-Katalog wird geladen…",
  "Catalog unavailable. Your saved favorites are kept.":"Katalog nicht erreichbar. Gespeicherte Favoriten bleiben erhalten.",
  "No interests selected: Look Outside will stay off.":"Keine Interessen ausgewählt: Look Outside bleibt aus.",
  "AND needs an aircraft interest and an airline. Look Outside will stay off until both are selected.":"UND benötigt ein Flugzeuginteresse und eine Airline. Look Outside bleibt aus, bis beides ausgewählt ist.",
  "All nearby aircraft can match within the distance and altitude limits.":"Alle nahen Flugzeuge innerhalb der Entfernungs- und Höhengrenzen können passen.",
  "Selected interests":"Ausgewählte Interessen",
  "Aircraft interests":"Flugzeuginteressen",
  "Remove":"Entfernen",
  "Favorite limit reached. Remove a favorite to add another.":"Favoritenlimit erreicht. Erst einen Favoriten entfernen.",

  "Aircraft & map":"Flugzeuge & Karte",
  "Home radar radius (km)":"Radar-Radius am Heimstandort (km)",
  "Enable map gestures":"Kartengesten aktivieren",
  "Return Home after inactivity (seconds)":"Rückkehr zum Heimstandort nach Inaktivität (Sekunden)",
  "Aircraft selection":"Flugzeugauswahl",
  "Closest":"Am nächsten",
  "Interesting":"Interessant",
  "Interesting keeps an aircraft on screen for at least 20 seconds while it remains nearby.":"Interessant zeigt ein Flugzeug mindestens 20 Sekunden, solange es in der Nähe bleibt.",
  "Enable aircraft interest scoring":"Interessante Flugzeuge bewerten",
  "Look Outside":"Schau nach draußen",
  "Enable Look Outside":"Look Outside aktivieren",
  "On Mini, focuses on one aircraft with its local livery and a softly dimmed map.":"Auf dem Mini steht ein Flugzeug mit lokaler Livery vor einer leicht abgedunkelten Karte im Fokus.",
  "Nearby, low aircraft may be visible. Altitude is above sea level; weather and terrain are not considered.":"Nahe, niedrige Flugzeuge können sichtbar sein. Die Höhe gilt über Meer; Wetter und Gelände werden nicht berücksichtigt.",
  "Look Outside maximum distance (km)":"Schau nach draußen: maximale Entfernung (km)",
  "Look Outside maximum altitude (m)":"Schau nach draußen: maximale Höhe (m)",
  "Find a place or airport":"Ort oder Flughafen suchen",
  "Place, airport, IATA or ICAO…":"Ort, Flughafen, IATA oder ICAO…",
  "Search works offline using place and airport lists on your device.":"Die Suche verwendet die Offline-Orts- und Flughafenlisten auf deinem Gerät.",
  "Search by place, airport name, IATA or ICAO code.":"Nach Ort, Flughafenname, IATA- oder ICAO-Code suchen.",
  "Firmware":"Firmware",
  "Keep your PlaneSlate up to date with the latest features and fixes.":"Halte dein PlaneSlate mit neuen Funktionen und Verbesserungen aktuell.",
  "Check for updates to begin.":"Suche zuerst nach Updates.",
  "Update queued.":"Update wartet auf den Datenzugriff.",
  "Checking firmware…":"Firmware wird geprüft…",
  "Installing firmware…":"Firmware wird installiert…",
  "Verifying firmware…":"Firmware wird verifiziert…",
  "Firmware update available.":"Firmware-Update verfügbar.",
  "Firmware installed. Restarting…":"Firmware installiert. Neustart…",
  "Official firmware download unavailable.":"Offizieller Firmware-Download nicht erreichbar.",
  "No newer compatible firmware or invalid manifest.":"Keine neuere passende Firmware oder ungültige Release-Datei.",
  "Firmware verification/download failed. Previous firmware retained.":"Firmware-Prüfung oder Download fehlgeschlagen. Bisherige Firmware bleibt erhalten.",
  "Wi-Fi or valid clock unavailable.":"WLAN oder gültige Uhrzeit fehlt.",
  "Firmware update busy":"Firmware-Update läuft",
  "Device name (optional)":"Gerätename (optional)",
  "Leave empty for the product name. Use the permanent NFC URL for stickers.":"Leer lassen für den Produktnamen. Für Aufkleber die dauerhafte NFC-Adresse verwenden.",
  "Permanent NFC URL":"Dauerhafte NFC-Adresse",
  "Local names active":"Lokale Namen aktiv",
  "Local names are not available yet. Use the IP address.":"Lokale Namen sind noch nicht verfügbar. Bitte die IP-Adresse verwenden.",
  "Invalid device name.":"Ungültiger Gerätename. Bitte 1–36 Buchstaben oder Ziffern verwenden oder leer lassen.",
  "Open the Local WebUI address on your home Wi-Fi.":"Im Heim-WLAN die Local-WebUI-Adresse öffnen.",
  "On PLANESLATE-Setup open http://192.168.4.1/. On your home Wi-Fi use the device address shown above.":"Im PLANESLATE-Setup-WLAN http://192.168.4.1/ öffnen. Im Heim-WLAN die oben angezeigte Geräteadresse verwenden.",
  "Help improve PlaneSlate by voluntarily reporting missing liveries and unresolved airlines.": "Hilf mit, PlaneSlate zu verbessern, indem du fehlende Liveries und unbekannte Airlines freiwillig meldest.",
  "LOCAL SETUP": "LOKALE EINRICHTUNG",
  "Desktop preview. Wi-Fi and device actions are simulated.": "Desktop-Vorschau. WLAN und Geräteaktionen werden simuliert.",
  "YOUR WINDOW TO THE SKY": "DEIN FENSTER ZUM HIMMEL",
  "A little setup.": "Kurz einrichten.",
  "A sky full of stories.": "Der Himmel voller Geschichten.",
  "Connect your PlaneSlate to Wi-Fi and choose where to look.": "Verbinde PlaneSlate mit dem WLAN und wähle deinen Standort.",
  "Your settings stay on your device.": "Deine Einstellungen bleiben auf deinem Gerät.",
  "Connecting to PlaneSlate…": "Verbindung mit PlaneSlate…",
  "Keep this page open while we check the device.": "Bitte diese Seite während der Geräteprüfung geöffnet lassen.",
  "Applies to the display and this setup page.": "Gilt für das Display und diese Einrichtungsseite.",
  "Connect to Wi-Fi": "Mit WLAN verbinden",
  "Use a 2.4 GHz home network.": "Verwende ein 2,4-GHz-Heimnetz.",
  "Available Wi-Fi networks": "Verfügbare WLAN-Netze",
  "Searching for networks...": "Netze werden gesucht…",
  "Search again": "Erneut suchen",
  "Searching nearby 2.4 GHz networks.": "Suche nach 2,4-GHz-Netzen in der Nähe.",
  "Hidden network or enter name manually": "Verstecktes Netz oder Name manuell eingeben",
  "Network name": "Netzwerkname",
  "Your Wi-Fi network": "Dein WLAN-Netz",
  "Wi-Fi password": "WLAN-Passwort",
  "Show": "Anzeigen",
  "Hide": "Verbergen",
  "Enter network password": "Netzwerkpasswort eingeben",
  "Your password is saved only on PlaneSlate.": "Dein Passwort wird nur auf PlaneSlate gespeichert.",
  "This is an open network with no password": "Offenes Netzwerk ohne Passwort",
  "Choose your location": "Standort auswählen",
  "Use current location": "Aktuellen Standort verwenden",
  "Uses your phone or computer location after permission. Browser location access requires HTTPS or localhost; on the device HTTP page, use offline search or manual coordinates.": "Verwendet nach Freigabe den Standort deines Smartphones oder Computers. Der Browser benötigt HTTPS oder localhost; auf der HTTP-Geräteseite bitte Offline-Suche oder manuelle Koordinaten verwenden.",
  "Finding your current location…": "Aktueller Standort wird ermittelt…",
  "Current location": "Aktueller Standort",
  "Location selected. Check the timezone, then save your settings.": "Standort übernommen. Zeitzone prüfen und Einstellungen speichern.",
  "Timezone suggested from your browser. You can change it.": "Zeitzone vom Browser vorgeschlagen. Du kannst sie ändern.",
  "Location access requires HTTPS or localhost. Use offline search or enter coordinates manually.": "Standortzugriff benötigt HTTPS oder localhost. Bitte Offline-Suche oder manuelle Koordinaten verwenden.",
  "Location access is unavailable in this browser. Use offline search or enter coordinates manually.": "Dieser Browser unterstützt keinen Standortzugriff. Bitte Offline-Suche oder manuelle Koordinaten verwenden.",
  "Location permission was denied. Use offline search or enter coordinates manually.": "Standortfreigabe wurde verweigert. Bitte Offline-Suche oder manuelle Koordinaten verwenden.",
  "Your location could not be found. Try again, or use offline search or manual coordinates.": "Standort konnte nicht ermittelt werden. Bitte erneut versuchen, die Offline-Suche oder manuelle Koordinaten verwenden.",
  "Location lookup timed out. Try again, or use offline search or manual coordinates.": "Standortsuche hat zu lange gedauert. Bitte erneut versuchen, die Offline-Suche oder manuelle Koordinaten verwenden.",
  "Location fields changed while searching. Your edits are kept; try again to use your current location.": "Standortfelder wurden während der Suche geändert. Deine Eingaben bleiben erhalten; für den aktuellen Standort erneut versuchen.",
  "This is the centre of your local radar.": "Dies ist der Mittelpunkt deines lokalen Radars.",
  "Find a town or city": "Ort oder Stadt suchen",
  "Start typing a place name…": "Ortsnamen eingeben…",
  "Search works offline using the city list on your device.": "Die Suche verwendet die Offline-Ortsliste auf deinem Gerät.",
  "Set coordinates manually": "Koordinaten manuell eingeben",
  "Location name": "Standortname",
  "Home, or a nearby place": "Zuhause oder ein Ort in der Nähe",
  "Latitude": "Breitengrad",
  "Longitude": "Längengrad",
  "Local timezone": "Lokale Zeitzone",
  "Suggested from your location. You can change it.": "Vom Standort vorgeschlagen. Du kannst sie ändern.",
  "Searching places on PlaneSlate…": "Orte werden auf PlaneSlate gesucht…",
  "Loading timezones…": "Zeitzonen werden geladen…",
  "Used to start a new day in TODAY statistics.": "Für den Tageswechsel der HEUTE-Statistik.",
  "Flight data": "Flugdaten",
  "ADS-B source":"ADS-B-Datenquelle",
  "Traffic sources":"Verkehrsdaten",
  "Both":"Beide",
  "Position source priority":"Bevorzugte Positionsquelle",
  "Merge matching aircraft":"Übereinstimmende Flugzeuge zusammenführen",
  "Matching contacts use the preferred source while its position is current.":"Bei übereinstimmenden Kontakten hat die bevorzugte Quelle Vorrang, solange ihre Position aktuell ist.",
  "Own receiver":"Eigener Empfänger",
  "FLARM source":"FLARM-Datenquelle",
  "Receiver protocol":"Empfängerprotokoll",
  "Receiver address or listening port":"Empfängeradresse oder UDP-Port",
  "Show other FLARM and OGN aircraft":"Andere FLARM- und OGN-Flugzeuge anzeigen",
  "Enter the FLARM Hub base address on your network.":"Gib die Adresse des FLARM Hub in deinem Netzwerk ein.",
  "Send NMEA datagrams to the PlaneSlate IP address and this port.":"Sende NMEA-Datagramme an die IP-Adresse von PlaneSlate und diesen Port.",
  "Enter the host and port of your FLARM NMEA stream.":"Gib Host und Port des FLARM-NMEA-Streams ein.",
  "Enter the host and port of a local OGN APRS stream. The OGN directory is used to check tracking permissions.":"Gib Host und Port eines lokalen OGN-APRS-Streams ein. Das OGN-Verzeichnis dient zur Prüfung der Tracking-Freigaben.",
  "External sources":"Externe Quellen",
  "Only own ADS-B receiver":"Nur eigener ADS-B-Empfänger",
  "Hybrid: own receiver + external sources":"Hybrid: eigener Empfänger + externe Quellen",
  "Receiver JSON address":"JSON-Adresse des Empfängers",
  "PiAware / dump1090-fa or readsb aircraft.json. Use a reachable address on your home network.":"PiAware / dump1090-fa oder readsb aircraft.json. Verwende eine erreichbare Adresse in deinem Heimnetz.",
  "Only own receiver: no external aircraft lookups. Hybrid: own positions take priority; external sources add aircraft in the selected area. If one source fails, the other continues.":"Nur eigener Empfänger: keine externen Flugzeugabfragen. Hybrid: eigene Positionen haben Vorrang; externe Quellen ergänzen Flugzeuge im eingestellten Bereich. Fällt eine Quelle aus, arbeitet die andere weiter.",
  "Receiver positions update every second. In Hybrid, external sources update every 30 seconds.":"Eigene Positionen werden sekündlich aktualisiert. Im Hybrid-Modus werden externe Quellen alle 30 Sekunden aktualisiert.",
  "SkyAware metadata is loaded locally when available. Other compatible feeds can supply registration and type directly.":"SkyAware-Metadaten werden bei Verfügbarkeit lokal geladen. Andere kompatible Datenquellen können Registrierung und Typ direkt liefern.",
  "Maps, routes and other online features may still use the Internet.":"Karten, Routen und andere Online-Funktionen können weiterhin das Internet verwenden.",
  "Direct from the provider to your PlaneSlate.": "Direkt vom Anbieter auf dein PlaneSlate.",
  "No account or API key": "Kein Konto oder API-Schlüssel",
  "ADSB.lol is the primary source. PlaneSlate switches to adsb.fi when it fails and checks the primary again after five minutes.": "ADSB.lol ist die Hauptquelle. Bei Fehlern wechselt PlaneSlate zu adsb.fi und prüft die Hauptquelle nach fünf Minuten erneut.",
  "adsb.fi data is for personal, non-commercial use.": "adsb.fi-Daten sind für die persönliche, nicht kommerzielle Nutzung bestimmt.",
  "Terms and attribution": "Nutzungsbedingungen und Quellenangabe",
  "Missing liveries and airlines": "Fehlende Liveries und Airlines",
  "Report missing liveries and airlines voluntarily": "Fehlende Liveries und Airlines freiwillig melden",
  "Missing liveries include aircraft type, airline ICAO and registration. Unresolved airlines include registration, ICAO/IATA and registration country when available. Registrations and airline evidence are visible only in Admin. No location or flight history. Reports are limited and deduplicated for 7 days. You can turn this off here at any time.": "Fehlende Liveries enthalten Flugzeugtyp, Airline-ICAO und Registrierung. Unbekannte Airlines enthalten Registrierung, ICAO/IATA und Registrierungsland, soweit vorhanden. Registrierungen und Airline-Prüfhinweise sind nur im Admin sichtbar. Keine Standorte oder Flugverläufe. Meldungen sind begrenzt und für 7 Tage gegen Wiederholungen gesperrt. Hier jederzeit abschaltbar.",
  "Save & connect": "Speichern & verbinden",
  "The setup hotspot stays available if Wi-Fi cannot connect.": "Der Setup-Hotspot bleibt bei fehlgeschlagener WLAN-Verbindung verfügbar.",
  "Device status & maintenance": "Gerätestatus & Wartung",
  "SD card": "SD-Karte",
  "Livery library": "Livery-Bibliothek",
  "Show Airline Logos":"Airline-Logos anzeigen",
  "Local traffic": "Lokaler Flugverkehr",
  "TODAY storage": "HEUTE-Speicher",
  "Restart device": "Gerät neu starten",
  "Factory reset settings": "Einstellungen zurücksetzen",
  "Reset removes saved Wi-Fi and device settings. It does not erase SD-card artwork or daily data.": "Zurücksetzen entfernt WLAN- und Geräteeinstellungen. Bilder und Tagesdaten auf der SD-Karte bleiben erhalten.",
  "Local first. Yours to keep.": "Lokal. Unabhängig. Für dich.",
  "Place data: GeoNames · CC BY 4.0": "Ortsdaten: GeoNames · CC BY 4.0",
  "Setup instructions": "Anleitung",
  "Join": "Verbinde dich mit",
  "then open": "öffne dann",
  "or scan this QR code. Home Wi-Fi credentials are not needed to open this page.": "oder scanne diesen QR-Code. Zum Öffnen dieser Seite werden keine Heim-WLAN-Zugangsdaten benötigt.",
  "Cannot reach PlaneSlate. Rejoin its Wi-Fi and reload this page.": "PlaneSlate nicht erreichbar. Mit seinem WLAN verbinden und die Seite neu laden.",
  "Starting up": "Startet",
  "Ready for setup": "Bereit zur Einrichtung",
  "Connecting to your Wi-Fi…": "Verbindung mit deinem WLAN…",
  "Connected to your Wi-Fi": "Mit deinem WLAN verbunden",
  "Reconnecting…": "Verbindung wird wiederhergestellt…",
  "Saved settings need attention": "Gespeicherte Einstellungen prüfen",
  "Wi-Fi could not start": "WLAN konnte nicht starten",
  "Settings could not be read. You can explicitly reset them below.": "Einstellungen nicht lesbar. Du kannst sie unten bewusst zurücksetzen.",
  "Join your home Wi-Fi and open planeslate.local. The setup hotspot closes after one minute.": "Mit dem Heim-WLAN verbinden und planeslate.local öffnen. Der Setup-Hotspot schließt nach einer Minute.",
  "Connected through PLANESLATE-Setup · 192.168.4.1": "Verbunden über PLANESLATE-Setup · 192.168.4.1",
  "Your saved settings are kept while we retry.": "Gespeicherte Einstellungen bleiben beim erneuten Verbinden erhalten.",
  "A password is saved. Leave this blank to keep it for the same network.": "Passwort gespeichert. Für dasselbe Netzwerk leer lassen, um es beizubehalten.",
  "Connection interrupted": "Verbindung unterbrochen",
  "On PLANESLATE-Setup open http://192.168.4.1/. On your home Wi-Fi use planeslate.local.": "Im PLANESLATE-Setup http://192.168.4.1/ öffnen. Im Heim-WLAN planeslate.local verwenden.",
  "Wait for PlaneSlate to connect first.": "Bitte zuerst die Verbindung zu PlaneSlate abwarten.",
  "The device could not complete that action.": "Das Gerät konnte die Aktion nicht abschließen.",
  "Choose your Wi-Fi network": "WLAN-Netz auswählen",
  "Strong": "Stark",
  "Good": "Gut",
  "Weak": "Schwach",
  " - Secured": " - Geschützt",
  " - Open": " - Offen",
  " - Saved / manual": " - Gespeichert / manuell",
  "Searching nearby networks...": "Netze in der Nähe werden gesucht…",
  "Search did not finish. Try again shortly, or enter the network name manually.": "Suche nicht abgeschlossen. Erneut versuchen oder Netzwerknamen manuell eingeben.",
  "Select your network. Hidden networks can be entered manually.": "Netz auswählen. Versteckte Netze können manuell eingegeben werden.",
  "No networks found. Search again or enter the name manually.": "Keine Netze gefunden. Erneut suchen oder Namen manuell eingeben.",
  "Leave the password blank to keep the saved password.": "Passwort leer lassen, um das gespeicherte beizubehalten.",
  "Enter the password for the selected network.": "Passwort für das gewählte Netzwerk eingeben.",
  "Loading the offline place list from PlaneSlate…": "Offline-Ortsliste wird von PlaneSlate geladen…",
  "Search by town or city. Country codes help distinguish places with the same name.": "Ort oder Stadt suchen. Länderkürzel helfen bei gleichnamigen Orten.",
  "The place list could not load. Try again, or enter coordinates below.": "Ortsliste nicht geladen. Erneut versuchen oder unten Koordinaten eingeben.",
  "No matching place. Try a nearby town or enter coordinates below.": "Kein passender Ort. Nachbarort versuchen oder Koordinaten eingeben.",
  "Choose a Wi-Fi network or enter its name manually.": "WLAN-Netz auswählen oder Namen manuell eingeben.",
  "Choose a place or enter its name and coordinates.": "Ort auswählen oder Namen und Koordinaten eingeben.",
  "Restart PlaneSlate now?": "PlaneSlate jetzt neu starten?",
  "Clear saved Wi-Fi and device settings and restart setup?SD-card artwork and daily data will stay on the card.": "WLAN- und Geräteeinstellungen löschen und Einrichtung neu starten?Bilder und Tagesdaten bleiben auf der SD-Karte.",
  "Choose your timezone": "Zeitzone auswählen",
  "Saved. Settings updated.": "Gespeichert. Einstellungen aktualisiert.",
  "Saved. Connecting to your Wi-Fi; the setup hotspot stays available if connection fails.": "Gespeichert. WLAN wird verbunden; bei Fehler bleibt der Setup-Hotspot verfügbar.",
  "Restarting. Reopen planeslate.local in a moment.": "Neustart. Gleich planeslate.local erneut öffnen.",
  "Settings cleared. Rejoin PLANESLATE-Setup after restart.": "Einstellungen gelöscht. Nach dem Neustart mit PLANESLATE-Setup verbinden.",
  "Invalid language.": "Ungültige Sprache.",
  "Invalid reporting choice.": "Ungültige Meldeauswahl.",
  "Complete Wi-Fi, location and timezone first.": "Zuerst WLAN, Standort und Zeitzone vervollständigen.",
  "Check the network name, location and timezone.": "Netzwerkname, Standort und Zeitzone prüfen.",
  "Reload this page before trying again.": "Vor dem nächsten Versuch diese Seite neu laden.",
  "Enter the password for this network, or choose an open network.": "Passwort für dieses Netz eingeben oder offenes Netzwerk auswählen.",
  "Wi-Fi passwords need 8–63 characters or a 64-digit hexadecimal key.": "WLAN-Passwörter benötigen 8–63 Zeichen oder einen 64-stelligen Hex-Schlüssel.",
  "Settings were not confirmed saved. Reopen setup before retrying.": "Speichern nicht bestätigt. Setup vor dem nächsten Versuch neu öffnen.",
  "Livery Library": "Livery-Bibliothek",
  "PlaneSlate uses a local livery library on the SD card. You decide when to check for and install updates.": "PlaneSlate verwendet eine lokale Livery-Bibliothek auf der SD-Karte. Du entscheidest selbst, wann nach Aktualisierungen gesucht und ein Update installiert wird.",
  "Check for updates": "Nach Updates suchen",
  "Install update": "Update installieren",
  "Installed version:": "Installierte Version:",
  "Latest version:": "Neueste Version:",
  "Waiting to access the SD card.": "Auftrag wartet auf den Datenzugriff.",
  "Checking for updates…": "Suche nach Updates…",
  "Update available": "Update verfügbar",
  "Installing liveries and catalogs…": "Liveries und Kataloge werden installiert…",
  "Liveries and catalogs successfully installed.": "Liveries und Kataloge erfolgreich installiert.",
  "Duration": "Dauer",
  "Average speed": "Durchschnitt",
  "Up to date": "Aktuell",
  "about": "ca.",
  "remaining": "verbleibend",
};
let language = 'en';
function t(text) { return language === 'de' ?(translations[text] || text) : text; }
const englishText = text => Object.keys(translations).find(key => translations[key] === text) || text;
function setLanguage(value) {
  language = value === 'de' ?'de' : 'en'; document.documentElement.lang = language;
  const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  while (walker.nextNode()) {
    const node = walker.currentNode, text = node.data.trim(), key = englishText(text);
    if (translations[key]) node.data = node.data.replace(text,t(key));
  }
  for (const element of document.querySelectorAll('[placeholder], [alt], [aria-label]'))
    for (const attr of ['placeholder','alt','aria-label']) if (element.hasAttribute(attr))
      element.setAttribute(attr,t(englishText(element.getAttribute(attr))));
  if (current) state(current);
  if (lastNetworks) networksFound(lastNetworks);
  if(typeof lookFavorites !== "undefined"){updateLookMode();for(const kind of Object.keys(lookFavorites)){renderLookFavorites(kind);if(lookCatalog)searchLook(kind);}if(lookCatalog)$('look-catalog-status').textContent=lookCatalog.airlines.length+' '+t('Airlines')+' · '+lookCatalog.types.length+' '+t('Aircraft types');}
}
$('language').addEventListener('change', () => setLanguage($('language').value));
const normalize = s => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLocaleLowerCase();
function message(text, error = false) { $('message').hidden = false; $('message').textContent = t(text); $('message').classList.toggle('error', error); }
async function read(url) { const r = await fetch(url, {cache:'no-store'}); if (!r.ok) throw Error(t('Cannot reach PlaneSlate. Rejoin its Wi-Fi and reload this page.')); return r.json(); }
function renderRainRadarStatus(s){
  const radar=s.weather_radar||{},select=$('rain-radar-color');
  const colors=Array.isArray(radar.color_schemes)?radar.color_schemes:[];
  $('rain-radar-color-option').hidden=colors.length<2;
  if(!colors.length&&s.rain_radar_color!==undefined&&!Array.from(select.options).some(o=>Number(o.value)===s.rain_radar_color))select.add(new Option('Color '+s.rain_radar_color,String(s.rain_radar_color)));
  if(colors.length){
    const selected=Number(select.value||s.rain_radar_color||2);
    if(select.dataset.schemes!==JSON.stringify(colors)){
      select.replaceChildren(...colors.map(c=>new Option(c.name,String(c.id))));
      if(!colors.some(c=>c.id===selected))select.add(new Option('Unavailable ('+selected+')',String(selected)));
      select.value=String(selected);select.dataset.schemes=JSON.stringify(colors);
    }
  }
  const at=value=>value?new Intl.DateTimeFormat(undefined,{dateStyle:'short',timeStyle:'short',...(s.timezone_name?{timeZone:s.timezone_name}:{})}).format(new Date(value*1000)):'—';
  const stale=radar.frame&&Date.now()/1000-radar.frame>1800;
  $('rain-radar-status').textContent=[s.rain_radar_enabled?'Enabled':'Disabled','LibreWXR','Frame: '+at(radar.frame)+(stale?' · Stale':''),'Last successful update: '+at(radar.last_successful_update),'Cache: '+(radar.cached_tiles||0)+' tiles · '+Math.round((radar.cache_bytes||0)/1024)+' KB',radar.error||''].filter(Boolean).join(' · ');
}
$('rain-radar-opacity').addEventListener('input',()=>{$('rain-radar-opacity-value').value=$('rain-radar-opacity').value+'%';});
function state(s) {
  renderRainRadarStatus(s);
  const firmwarePreference=$('auto-firmware-checks');
  if(firmwarePreference&&!firmwarePreferenceSaving){
    firmwarePreference.checked=s.auto_firmware_checks!==false;
    firmwarePreference.disabled=firmwareBusy;
  }
  $('local-webui').textContent=s.local_webui_url||'—';$('nfc-url').textContent=s.nfc_url||'—';
  $('ip-url').textContent=s.address?'http://'+s.address+'/':s.setup_hotspot?'http://192.168.4.1/':'—';
  $('mdns-status').textContent=t(s.mdns_ready?'Local names active':'Local names are not available yet. Use the IP address.');
  $('system-product').textContent=s.product;$('system-version').textContent=s.version;
  for(const button of document.querySelectorAll('[data-copy-url]'))button.disabled=firmwareBusy||!$(''+button.dataset.copyUrl).textContent.startsWith('http://');
  $('preview').hidden = !s.simulation; $('product').textContent = s.product.toUpperCase();
  const phases = {starting:t('Starting up'), setup:t('Ready for setup'), connecting:t('Connecting to your Wi-Fi…'), online:t('Connected to your Wi-Fi'), reconnecting:t('Reconnecting…'), storage_error:t('Saved settings need attention'), network_error:t('Wi-Fi could not start')};
  $('state').textContent = phases[s.phase] || s.phase;
  $('dot').classList.toggle('online', s.phase === 'online');
  $('carto-key-status').textContent = t(s.carto_key_active ?'CARTO key saved on this device.' : 'No active CARTO key. CARTO selections use OSM.');
  if(['dark-matter','positron','voyager'].includes(s.map_style)&&s.map_fallback&&s.map_error)$('carto-key-status').textContent+=' '+t('CARTO unavailable; showing OSM.')+' '+t(s.map_error);
  $('connection-detail').textContent = s.storage_error ?t('Settings could not be read. You can explicitly reset them below.') : s.phase === 'online' ?t('Open the Local WebUI address on your home Wi-Fi.') : s.setup_hotspot ?t('Connected through PLANESLATE-Setup · 192.168.4.1') : t('Your saved settings are kept while we retry.');
  $('version').textContent = s.version; $('sd').textContent = s.sd_status; $('liveries').textContent = s.livery_status; $('development').textContent = s.display_status;
  $('firmware-installed').textContent=s.version;
  $('traffic').textContent = s.traffic_status; $('today').textContent = s.today_status;
  const ogn=s.ogn;
  $('ogn-status').textContent=ogn?[ogn.connection!=='disabled'?'OGN: '+ogn.connection:'',
    ogn.receiver&&ogn.receiver!=='disabled'?t('Own receiver')+': '+ogn.receiver:'',ogn.active+' active',
    ogn.last_position_age_seconds==null?'No aircraft packet yet':'Last packet '+ogn.last_position_age_seconds+' s ago',
    ogn.directory_ready?'DDB updated '+Math.floor(ogn.directory_age_seconds/60)+' min ago':
      ogn.directory_error||(ogn.connection!=='disabled'?'Directory unavailable':''),
    ogn.error,ogn.receiver_error].filter(Boolean).join(' · '):'';
  updateSaveState();
  if(firmwareBusy)firmwareLock(true);
}
async function refresh(first = false) {
  first=first||savedSignature===null;
  try {
    const s = await read('/api/status'); current = s; state(s);
    if (first) {
      fillDisplay(s);
      $('language').value = s.language || 'en'; setLanguage($('language').value);
      $('receiver-mode').value=s.receiver_mode||'external';$('receiver-url').value=s.receiver_url||'';
      $('flight-data-mode').value=s.adsb_enabled===false?'flarm':s.ogn_enabled===true?'both':'adsb';
      $('flight-data-priority').value=s.flight_data_prefer_flarm===true?'flarm':'adsb';
      $('ogn-source').value=s.ogn_source||'external';$('ogn-protocol').value=s.ogn_protocol||'flarm_hub';
      $('ogn-receiver').value=s.ogn_receiver||'';$('ogn-radius').value=s.ogn_radius_km??100;
      $('ogn-gliders').checked=s.ogn_gliders!==false;$('ogn-other').checked=s.ogn_other!==false;
      $('ogn-merge').checked=s.ogn_merge!==false;flightDataVisibility();
      $('missing-reporting').checked = s.missing_reporting === true;
      $('radius-km').value = s.radius_km ?? 25;
      $('radar-style').value=s.radar_symbol_style||'categories';
      $('map-style').value = ['osm','dark-matter','positron','voyager'].includes(s.map_style) ?s.map_style : 'osm';
      updateMapOptions();
      $('map-touch').checked = false;
      $('map-return').value = s.map_return_seconds ?? 10;
      $('aircraft-selection').value = s.aircraft_selection ?? 'closest';
      $('interest-enabled').checked = s.interest_enabled !== false;
      $('special-highlights').checked = s.show_special_highlights !== false;
      $('special-priority').value = s.special_aircraft_priority || 'medium';
      $('look-enabled').checked = s.look_outside_enabled !== false;
      $('look-distance').value = s.look_outside_distance_km ?? 8;
      $('look-altitude').value = s.look_outside_altitude_m ?? 3000;
      fillLookPreferences(s);fillSelection(s);
      $('mini-interaction').hidden = true;
      $('micro-interaction').hidden = true;
      $('device-name').value=s.device_name||'';
      $('ssid').value = s.ssid; $('location-name').value = s.location_name;
      $('latitude').value = s.latitude ?? ''; $('longitude').value = s.longitude ?? '';
      $('timezone').value = s.timezone_name || (zones.find(z => z.rule === s.timezone)?.name ?? ''); $('open-network').checked = !!s.ssid && !s.password_saved;
      $('password-hint').textContent = s.password_saved ?t('A password is saved. Leave this blank to keep it for the same network.') : t('Your password is saved only on PlaneSlate.');
      $('password').disabled = $('open-network').checked;
      if (s.location_name) { $('selected').textContent = s.location_name; $('selected').hidden = false; }
      savedSignature=draftSignature();saveUncertain=false;updateSaveState();
    }
  } catch (e) { $('state').textContent = t('Connection interrupted');
  $('connection-detail').textContent = t('On PLANESLATE-Setup open http://192.168.4.1/. On your home Wi-Fi use the device address shown above.'); if (first) message(e.message, true); }
}
async function post(path, body, signal) {
  if (!current) throw Error(t('Wait for PlaneSlate to connect first.'));
  const r = await fetch(path, {method:'POST',headers:{'Content-Type':'application/json','X-PlaneSlate-Request':current.request_key},body:JSON.stringify(body),signal});
  const reply = await r.json(); if (!r.ok) {const error=Error(t(reply.error) || t('The device could not complete that action.'));error.status=r.status;throw error;} return reply;
}
let scanning = false, lastNetworks;
function networksFound(rows) {
  lastNetworks = rows;
  const selected = $('ssid').value;
  $('networks').replaceChildren(new Option(t('Choose your Wi-Fi network'), ''));
  for (const n of rows) {
    const quality = n.rssi >= -60 ?t('Strong') : n.rssi >= -75 ?t('Good') : t('Weak');
    const option = new Option(n.ssid + ' - ' + quality + (n.secured ?t(' - Secured') : t(' - Open')), n.ssid);
    option.dataset.secured = String(n.secured); $('networks').append(option);
  }
  if (selected && !rows.some(n => n.ssid === selected)) $('networks').append(new Option(selected + t(' - Saved / manual'), selected));
  $('networks').value = selected;
}
async function scanNetworks() {
  if (scanning || !current) return;
  scanning = true; $('scan').disabled = true; $('scan-status').textContent = t('Searching nearby networks...');
  try {
    let result = await post('/api/wifi-scan', {start:true});
    for (let attempt = 0; result.state === 'scanning' && attempt < 20; ++attempt) {
      await new Promise(resolve => setTimeout(resolve, 1000));
      result = await post('/api/wifi-scan', {start:false});
    }
    if (result.state !== 'complete') throw Error(result.message || t('Search did not finish. Try again shortly, or enter the network name manually.'));
    networksFound(result.networks);
    $('scan-status').textContent = result.networks.length ?t('Select your network. Hidden networks can be entered manually.') : t('No networks found. Search again or enter the name manually.');
  } catch (e) { $('scan-status').textContent = t(e.message); }
  finally { scanning = false; $('scan').disabled = firmwareBusy; }
}
$('scan').addEventListener('click', scanNetworks);
$('networks').addEventListener('change', () => {
  const option = $('networks').selectedOptions[0]; if (!option?.value) return;
  if ($('ssid').value !== option.value) $('password').value = '';
  $('ssid').value = option.value;
  $('open-network').checked = option.dataset.secured === 'false';
  $('password').disabled = $('open-network').checked;
  $('password-hint').textContent = current?.ssid === option.value && current.password_saved ?t('Leave the password blank to keep the saved password.') : t('Enter the password for the selected network.');
});
$('ssid').addEventListener('input', () => { $('networks').value = ''; $('open-network').checked = false; $('password').disabled = false; });
const hybridPlaces=new PlaneSlatePlaces.Search();
const localPlaces=new PlaneSlatePlaces.Catalogs();
async function search() {
  placeAbort?.abort();placeAbort=new AbortController();
  const request=++placeRequest,query = normalize($('city').value.trim()); $('places').replaceChildren(); if (query.length < 2||!current) return;
  $('city-help').textContent=t('Searching places…');
  let rows,source;
  try { ({rows,source}=await hybridPlaces.search(query,{signal:placeAbort.signal,
    airports:(q,signal)=>post('/api/airports',{q},signal),
    offline:q=>{if(request===placeRequest)$('city-help').textContent=t('Loading offline place list…');return localPlaces.search(q);}})); }
  catch { if(request===placeRequest)$('city-help').textContent=t('The place list could not load. Try again, or enter coordinates below.');return; }
  if(request!==placeRequest||normalize($('city').value.trim())!==query)return;
  $('city-help').textContent=source==='online'?t('Online results · OpenStreetMap / Photon. Please confirm the suggested timezone.'):
    t('Offline results · Search by place, airport name, IATA or ICAO code.');
  for (const row of rows) {
    const button = document.createElement('button'); button.type = 'button'; button.textContent = row[0] + ', ' + row[1] + ((row[5]||row[6])?' · '+[row[5],row[6]].filter(Boolean).join(' / '):'');
    const detail = document.createElement('small'); detail.textContent = row[2]+', '+row[3]+' · '+(row[4]||t('Choose your timezone')); button.append(detail);
    button.addEventListener('click', () => {
      $('location-name').value = (row[0]+', '+row[1]).slice(0,80); $('latitude').value = row[2]; $('longitude').value = row[3];
      const zone = zones.find(z => z.name === row[4]); if(!timezoneManual)$('timezone').value = zone ?zone.name : '';
      $('selected').textContent = $('location-name').value; $('selected').hidden = false; $('places').replaceChildren(); $('city').value = '';
    });
    $('places').append(button);
  }
  if (!rows.length) { const note = document.createElement('p'); note.textContent = t('No matching place. Try a nearby town or enter coordinates below.'); $('places').append(note); }
}
$('timezone').addEventListener('change',()=>{timezoneManual=Boolean($('timezone').value);});
$('city').addEventListener('input', () => { placeAbort?.abort();++placeRequest;clearTimeout(timer); timer = setTimeout(search, 400); });
$('reveal').addEventListener('click', () => { const visible = $('password').type === 'password'; $('password').type = visible ?'text' : 'password'; $('reveal').textContent = visible ?t('Hide') : t('Show'); });
$('open-network').addEventListener('change', () => { $('password').disabled = $('open-network').checked; });

// Keep one shared form: switching tabs preserves every unsaved selection.
// DISPLAY_FRAME_CODEC_BEGIN
function decodeDisplayFrame(buffer) {
  const view=new DataView(buffer);
  if(view.byteLength<16||view.getUint32(0,false)!==0x50534631)throw Error('Invalid display frame');
  const width=view.getUint16(4,true),height=view.getUint16(6,true);
  const rectangular=width===1280&&height===720;
  if((!rectangular&&(![360,800].includes(width)||height!==width))||view.byteLength!==16+width*height*2)throw Error('Invalid display frame');
  const rgba=new Uint8ClampedArray(width*height*4),radius=width/2;
  for(let i=0;i<width*height;++i){const pixel=view.getUint16(16+2*i,true),at=4*i;
    rgba[at]=Math.round(((pixel>>11)&31)*255/31);rgba[at+1]=Math.round(((pixel>>5)&63)*255/63);rgba[at+2]=Math.round((pixel&31)*255/31);
    const x=i%width+.5-radius,y=Math.floor(i/width)+.5-radius;
    rgba[at+3]=rectangular||x*x+y*y<=radius*radius?255:0;
  }
  return {width,height,rgba,sequence:view.getUint32(8,true)};
}
// DISPLAY_FRAME_CODEC_END
const displayPreview={timer:null,controller:null,running:false,sequence:null};
function displayPreviewVisible(){return !document.hidden&&!$('panel-display')?.hidden&&!!$('panel-display');}
function scheduleDisplayPreview(){
  clearTimeout(displayPreview.timer);
  if(!displayPreviewVisible()){displayPreview.controller?.abort();return;}
  if($('display-preview-live').checked)displayPreview.timer=setTimeout(captureDisplayPreview,10000);
}
async function captureDisplayPreview(){
  if(displayPreview.running||!displayPreviewVisible())return;
  if(firmwareBusy||contentBusy){$('display-preview-status').textContent=t('Preview paused during installation.');scheduleDisplayPreview();return;}
  if(!current?.request_key){$('display-preview-status').textContent=t('Display preview unavailable.');scheduleDisplayPreview();return;}
  displayPreview.running=true;$('display-preview-refresh').disabled=true;
  $('display-preview-status').textContent=t('Capturing display…');
  const controller=new AbortController();displayPreview.controller=controller;
  const timeout=setTimeout(()=>controller.abort(),45000);
  try {
    const response=await fetch('/api/display-frame',{method:'POST',headers:{'Content-Type':'application/json','X-PlaneSlate-Request':current.request_key},body:'{}',cache:'no-store',signal:controller.signal});
    if(!response.ok){let error;try{error=await response.json();}catch{}throw Error(t(error?.error||'Display preview unavailable.'));}
    const frame=decodeDisplayFrame(await response.arrayBuffer());
    if(controller.signal.aborted||!displayPreviewVisible())return;
    const canvas=$('display-preview-canvas');canvas.width=frame.width;canvas.height=frame.height;canvas.style.borderRadius=frame.width===frame.height?'50%':'0';
    canvas.getContext('2d').putImageData(new ImageData(frame.rgba,frame.width,frame.height),0,0);
    canvas.hidden=false;displayPreview.sequence=frame.sequence;$('display-preview-download').disabled=false;
    $('display-preview-status').textContent=t('Preview updated')+' · '+new Date().toLocaleTimeString()+' · '+frame.width+' × '+frame.height;
  }catch(error){if(displayPreviewVisible())$('display-preview-status').textContent=error.name==='AbortError'?t('Display preview unavailable.'):error.message;}
  finally {clearTimeout(timeout);displayPreview.controller=null;displayPreview.running=false;$('display-preview-refresh').disabled=false;scheduleDisplayPreview();}
}
$('display-preview-refresh').addEventListener('click',captureDisplayPreview);

async function todayPosterCanvas(buffer){
  const size=new DataView(buffer).getUint32(0,true);
  if(size<2||size>8192||4+size>buffer.byteLength)throw Error('Poster unavailable.');
  const data=JSON.parse(new TextDecoder().decode(new Uint8Array(buffer,4,size)));
  if(!Array.isArray(data.rows)||data.rows.length<1||data.rows.length>3)throw Error('Poster unavailable.');
  const canvas=document.createElement('canvas');canvas.width=1200;canvas.height=1600;
  const ctx=canvas.getContext('2d'),ink='#112a24',muted='#426459',line='#b5c9b4';
  ctx.fillStyle='#f6f4ec';ctx.fillRect(0,0,1200,1600);
  try {
    const logo=new Image();
    logo.src='/planeslate-logo.svg';
    await logo.decode();
    // The horizontal brand asset has transparent margins around the wordmark.
    ctx.drawImage(logo,64,-14,340,170);
  } catch {
    ctx.fillStyle=ink;ctx.font='bold 37px system-ui';ctx.fillText('PlaneSlate',76,100);
  }
  ctx.fillStyle='#75a947';ctx.fillRect(77,125,89,7);
  ctx.fillStyle=ink;ctx.font='bold 61px system-ui';ctx.fillText(data.german?'Heute über':'Today over',76,221);
  ctx.font='bold 99px system-ui';ctx.fillText(data.location,76,330,1048);
  ctx.fillStyle=muted;ctx.font='30px system-ui';ctx.fillText(data.day,80,393);
  const labels=data.german?{special:'Besonderes Flugzeug',rare:'Seltener Gast',closest:'Nächster Vorbeiflug',low:'Tiefer Überflug',heavy:'Schweres Flugzeug',unusual_operator:'Seltener Betreiber',nearby:'Naher Vorbeiflug'}:
    {special:'Special Aircraft',rare:'Rare Visitor',closest:'Closest Flyby',low:'Low Flyby',heavy:'Heavy Aircraft',unusual_operator:'Unusual Operator',nearby:'Close Flyby'};
  const format=new Intl.NumberFormat(data.german?'de':'en',{minimumFractionDigits:1,maximumFractionDigits:1});
  let offset=4+size;
  for(const [index,row] of data.rows.entries()){
    const y=430+index*355,w=row.width||0,h=row.height||0;
    if(!Number.isInteger(w)||!Number.isInteger(h)||w<0||w>600||h<0||h>188||offset+w*h*4>buffer.byteLength)
      throw Error('Poster unavailable.');
    ctx.fillStyle=line;ctx.fillRect(78,y,1044,2);
    ctx.fillStyle=muted;ctx.font='bold 27px system-ui';ctx.fillText(labels[row.kind]||'',80,y+46,680);
    if(w&&h){
      const source=document.createElement('canvas');source.width=w;source.height=h;
      const rgba=new Uint8ClampedArray(buffer,offset,w*h*4);
      source.getContext('2d').putImageData(new ImageData(rgba,w,h),0,0);
      const scale=Math.min(990/w,205/h);
      ctx.drawImage(source,80,y+65+(205-h*scale)/2,w*scale,h*scale);
      offset+=w*h*4;
    }else{
      ctx.fillStyle=muted;ctx.font='bold 47px system-ui';
      ctx.fillText(row.callsign||row.registration||row.type,80,y+184,1020);
    }
    const description=[row.airline,row.type].filter(Boolean).join(' · ')||row.registration||row.callsign||'';
    ctx.fillStyle=ink;ctx.font='bold 33px system-ui';ctx.fillText(description,80,y+307,715);
    const distance=format.format(row.distance_km/(data.imperial?1.609344:1))+(data.imperial?' mi':' km');
    ctx.textAlign='right';ctx.font='30px system-ui';ctx.fillText([row.time,distance].filter(Boolean).join(' · '),1120,y+307,345);ctx.textAlign='left';
  }
  if(offset!==buffer.byteLength)throw Error('Poster unavailable.');
  ctx.fillStyle=muted;ctx.font='24px system-ui';ctx.fillText(data.german?'Kleinster beobachteter Abstand':'Closest observed distance',80,1555);
  return {canvas,day:data.day};
}
async function prepareTodayPoster(){
  const response=await fetch('/api/today-poster',{method:'POST',headers:{'Content-Type':'application/json','X-PlaneSlate-Request':current.request_key},body:'{}',cache:'no-store'});
  if(!response.ok){const detail=await response.json();throw Error(detail.error||'Poster unavailable.');}
  const {canvas,day}=await todayPosterCanvas(await response.arrayBuffer());
  const blob=await new Promise(resolve=>canvas.toBlob(resolve,'image/png'));
  if(!blob)throw Error('Poster unavailable.');
  return {blob,name:'PlaneSlate-Today-'+day+'.png'};
}

function downloadTodayPoster({blob,name}){
  const url=URL.createObjectURL(blob),link=document.createElement('a');
  link.href=url;link.download=name;
  document.body.append(link);link.click();link.remove();
  setTimeout(()=>URL.revokeObjectURL(url),1000);
}

$('today-poster-download').addEventListener('click',async()=>{
  const download=$('today-poster-download'),status=$('today-poster-status');
  download.disabled=true;
  status.textContent=t('Preparing poster…');
  try{
    downloadTodayPoster(await prepareTodayPoster());
    status.textContent='';
  }catch(error){status.textContent=t(error.message);}
  finally{download.disabled=false;}
});
$('display-preview-live').addEventListener('change',()=>{if($('display-preview-live').checked)captureDisplayPreview();else scheduleDisplayPreview();});
$('display-preview-download').addEventListener('click',()=>{
  const canvas=$('display-preview-canvas');if(canvas.hidden)return;
  canvas.toBlob(blob=>{if(!blob){$('display-preview-status').textContent=t('Could not download PNG.');return;}
    const url=URL.createObjectURL(blob),link=document.createElement('a');link.href=url;
    link.download='PlaneSlate-'+(current?.product||canvas.width)+'-'+new Date().toISOString().replace(/[:.]/g,'-')+'.png';
    document.body.append(link);link.click();link.remove();setTimeout(()=>URL.revokeObjectURL(url),1000);
  },'image/png');
});
document.addEventListener('visibilitychange',scheduleDisplayPreview);
const tabs=[...document.querySelectorAll('[role="tab"]')];
function showTab(name,focus=false) {
  if(name==='location'&&$('tab-location').hidden){
    if($('tab-location').hidden)name='display';
  }
  for(const tab of tabs){const active=tab.id==='tab-'+name;tab.setAttribute('aria-selected',String(active));tab.tabIndex=active?0:-1;$('panel-'+tab.id.slice(4)).hidden=!active;if(active&&focus)tab.focus();}
  scheduleDisplayPreview();
  if(name==='system'&&$('system-health').open)queueMicrotask(()=>refreshHealth());
}
const groups={location:[$('location')],aircraft:[$('aircraft-settings'),$('interests-settings'),$('watchlist-settings'),$('special-settings'),$('look-settings')],display:[$('display-preview-settings'),$('display-theme-settings'),$('display-settings'),$('brightness-settings'),$('night-settings'),$('screen-settings'),$('today-poster-settings'),$('radar-settings'),$('statistics-settings'),$('sky-settings'),$('timeline-settings'),$('clock-settings'),$('weather-settings')],connection:[$('ssid').closest('.card'),document.querySelector('.provider'),$('device-name').closest('.card'),$('location-model-provider')],system:[$('device-information'),$('firmware-settings'),$('content-settings'),$('maintenance-settings')]};
for(const [name,cards] of Object.entries(groups)) {
  const panel=document.createElement('section');panel.id='panel-'+name;panel.setAttribute('role','tabpanel');panel.setAttribute('aria-labelledby','tab-'+name);panel.hidden=name!=='location';
  $('settings').insertBefore(panel,$('message'));for(const card of cards)panel.append(card);
}
for(const tab of tabs) {
  tab.addEventListener('click',()=>showTab(tab.id.slice(4)));
  tab.addEventListener('keydown',event=>{
    const visible=tabs.filter(item=>!item.hidden),index=visible.indexOf(tab);
    let next;
    if(event.key==='ArrowRight')next=(index+1)%visible.length;
    if(event.key==='ArrowLeft')next=(index+visible.length-1)%visible.length;
    if(event.key==='Home')next=0;
    if(event.key==='End')next=visible.length-1;
    if(next!==undefined){event.preventDefault();showTab(visible[next].id.slice(4),true);}
  });
}
if(Object.hasOwn(groups,location.hash.slice(1)))showTab(location.hash.slice(1));
for(const [key,title,names] of [['local','Local',['Aircraft','Radar','Statistics']],['tracking','Track a Flight',['Flight','Route','Destination Weather']]]) {
  const group=document.createElement('fieldset');group.id=key+'-rotation';group.className='rotation-group';const legend=document.createElement('legend');legend.textContent=title;group.append(legend);
  names.forEach((name,i)=>{const row=document.createElement('div');row.className='rotation-row';const check=document.createElement('label');check.className='check';const input=document.createElement('input');input.type='checkbox';input.id=key+'-screen-'+i;input.checked=true;check.append(input,document.createTextNode(name));const duration=document.createElement('div');duration.className='duration-control';const label=document.createElement('label');label.htmlFor=key+'-seconds-'+i;label.textContent='Seconds';const seconds=document.createElement('input');seconds.id=label.htmlFor;seconds.type='number';seconds.min='1';seconds.max='120';seconds.value=i===0?'8':'6';duration.append(seconds,label);row.append(check,duration);group.append(row);});
  if(key==='tracking'){const hint=document.createElement('p');hint.className='hint';hint.textContent='Destination Weather rotates once the destination airport is known.';group.append(hint);}
  $('rotation-settings').append(group);
}
// Screen choices remain available with Auto Rotate off, including manual navigation.
for(const [key,name] of [['sky','Sky View'],['clock','Clock'],['weather','Weather'],['today-over','Today over …']]){
  const row=document.createElement('div');row.id=key+'-rotation';row.className='rotation-row';
  const label=document.createElement('label');label.className='check';const check=document.createElement('input');check.type='checkbox';check.id=key==='clock'||key==='today-over'?key+'-enabled':key+'-rotate';label.append(check,document.createTextNode(name));
  const duration=document.createElement('div');duration.className='duration-control';const seconds=key==='clock'?$('clock-duration'):document.createElement('input');if(key==='clock')seconds.previousElementSibling?.remove();seconds.id=key==='clock'?'clock-duration':key+'-seconds';seconds.type='number';seconds.min='1';seconds.max='120';seconds.value=key==='clock'?'10':'15';
  const unit=document.createElement('label');unit.htmlFor=seconds.id;unit.textContent='Seconds';duration.append(seconds,unit);row.append(label,duration);
  $('extra-rotation-settings').append(row);
  check.addEventListener('change',()=>{if(key!=='clock'&&key!=='today-over'&&check.checked)$(key+'-enabled').checked=true;screenCustomizationVisibility();});
}
let displayProduct='micro_360';
function screenCustomizationVisibility(){
  const plus=displayProduct==='plus_1280',large=plus||displayProduct==='mini_800',tracking=$('device-mode').value==='tracking';
  $('tracking-rotation').hidden=!tracking;$('local-rotation').hidden=tracking;
  $('timeline-settings').hidden=!plus;
  updateCustomInterests();
  $('radar-settings').hidden=!tracking&&!$('local-screen-1').checked;
  $('statistics-settings').hidden=tracking||!$('local-screen-2').checked;
  $('sky-settings').hidden=tracking||!large||!$('sky-enabled').checked||!$('sky-rotate').checked;
  $('weather-settings').hidden=tracking||!$('weather-enabled').checked||!$('weather-rotate').checked;
  $('weather-rotation').hidden=tracking;
  $('today-over-rotation').hidden=tracking;
  $('today-poster-settings').hidden=tracking||!$('today-over-enabled').checked;
  $('sky-rotation').hidden=tracking||!large;$('clock-settings').hidden=tracking||!$('clock-enabled').checked;
  $('clock-rotation').hidden=tracking;
  const secondsAvailable=!plus&&$('clock-style').value==='analog';
  $('clock-seconds-option').hidden=!secondsAvailable;$('clock-seconds').disabled=!secondsAvailable;
}
for(const key of ['local','tracking'])for(let i=0;i<3;i++)$(key+'-screen-'+i).addEventListener('change',screenCustomizationVisibility);
function receiverVisibility(){
  const active=$('flight-data-mode').value!=='flarm'&&$('receiver-mode').value!=='external';
  $('receiver-fields').hidden=!active;
  $('receiver-url').required=active;
  $('receiver-url').disabled=!active;
  $('adsb-external').hidden=$('receiver-mode').value==='only';
}
function flightDataVisibility(){
  const mode=$('flight-data-mode').value;
  const both=mode==='both', flarm=mode!=='adsb';
  $('adsb-source-box').hidden=mode==='flarm';
  $('flarm-source-box').hidden=!flarm;
  $('ogn-radius').disabled=!flarm;
  $('flight-data-combination').hidden=!both;
  $('flight-data-priority').disabled=!both||!$('ogn-merge').checked;
  receiverVisibility();

  const source=$('ogn-source').value;
  const protocol=$('ogn-protocol').value;
  const local=flarm&&source!=='external';
  const address=$('ogn-receiver');
  $('flarm-receiver-fields').hidden=!local;
  address.required=local;
  address.disabled=!local;
  $('ogn-attribution').hidden=source==='only'&&protocol!=='ogn_aprs';
  const [placeholder,hint]=({
    flarm_hub:['http://192.168.1.60','Enter the FLARM Hub base address on your network.'],
    nmea_tcp:['192.168.1.60:2000','Enter the host and port of your FLARM NMEA stream.'],
    nmea_udp:['4353','Send NMEA datagrams to the PlaneSlate IP address and this port.'],
    ogn_aprs:['192.168.1.60:50001','Enter the host and port of a local OGN APRS stream. The OGN directory is used to check tracking permissions.']
  })[protocol]||['',''];
  address.placeholder=placeholder;
  address.inputMode=protocol==='nmea_udp'?'numeric':'text';
  $('flarm-receiver-hint').textContent=t(hint);
}
for(const id of ['flight-data-mode','receiver-mode','ogn-source','ogn-protocol','ogn-merge'])
  $(id).addEventListener('change',flightDataVisibility);
const supportsRadarRunways=product=>product==='mini_800'||product==='plus_1280';
function displayVisibility(){ $('radar-runways-option').hidden=!supportsRadarRunways(displayProduct)||$('device-mode').value==='tracking'; $('radar-prediction-option').hidden=$('device-mode').value==='tracking'; $('rain-radar-option').hidden=$('device-mode').value!=='local'; $('airport-categories').hidden=!$('show-airports').checked; $('trail-colors').disabled=!$('show-trails').checked;$('tracking-entry').hidden=$('device-mode').value!=='tracking';$('rotation-settings').hidden=false;screenCustomizationVisibility(); }
$('clock-style').addEventListener('change',screenCustomizationVisibility);
$('show-airports').addEventListener('change',displayVisibility);
$('show-trails').addEventListener('change',displayVisibility);$('device-mode').addEventListener('change',displayVisibility);$('auto-rotate').addEventListener('change',displayVisibility);
function fillDisplay(s){
  const plus=s.product_id==='plus_1280';
  displayProduct=s.product_id||'micro_360';
  for(const option of ($('clock-style').options||[])){option.hidden=plus&&option.value==='analog';option.disabled=option.hidden;}
  $('screen-orientation').hidden=plus;$('screen-orientation-plus').hidden=!plus;
  $('screen-orientation-label').htmlFor=plus?'screen-orientation-plus':'screen-orientation';
  for(const key of ['local','tracking']){const label=$(key+'-screen-2').parentElement;if(label?.lastChild?.nodeType===3)label.lastChild.textContent=t(key==='local'?'Statistics':'Destination Weather');}
  $('night-enabled').checked=s.night_enabled===true;$('night-start').value=s.night_start??'22:00';$('night-end').value=s.night_end??'07:00';$('night-behavior').value=s.night_behavior??'dim';$('night-brightness').value=s.night_brightness??10;
  $('clock-enabled').checked=s.clock_enabled===true;$('clock-permanent').checked=s.clock_permanent===true;$('clock-24h').checked=s.clock_24h!==false;$('clock-date').checked=s.clock_date!==false;$('clock-weekday').checked=s.clock_weekday!==false;$('clock-seconds').checked=s.clock_seconds===true;$('clock-style').value=['split-flap','digital',...(plus?[]:['analog'])].includes(s.clock_style)?s.clock_style:'split-flap';$('clock-duration').value=s.clock_duration??10;
  $('tracking-radius').value=s.tracking_radius_km??50;$('tracking-other-aircraft').checked=s.tracking_show_other_aircraft===true;
  for(let i=0;i<7;i++)$('airport-category-'+i).checked=(s.airport_categories??[true,true,false,false,false,false,false])[i]===true;
  $('show-radar-runways').checked=s.show_radar_runways===true;
  $('radar-prediction').checked=s.radar_prediction===true;
  $('show-airports').checked=s.show_airports!==false;$('show-trails').checked=s.show_aircraft_trails!==false;$('trail-colors').checked=s.altitude_trail_colors!==false;
  $('auto-content-updates').checked=false;
  $('exclude-nearest-airport').checked=s.exclude_nearest_airport!==false;
  $('plus-radar-options').hidden=!plus;
  loadExtendedScreens(s,plus);
  $('show-aircraft-labels').checked=s.show_aircraft_labels!==false;$('show-label-altitude').checked=s.show_label_altitude!==false;$('show-radar-rings').checked=s.show_radar_rings!==false;$('selected-card').value=s.selected_card_expanded===false?'compact':'expanded';
  $('display-theme').value=s.display_theme==='light'?'light':'dark';$('device-mode').value=s.mode==='tracking'?'tracking':'local';$('tracking-flight').value=s.tracking_flight||'';$('brightness').value=s.brightness??80;$('screen-orientation').value=Number(s.screen_rotation??0).toFixed(1);$('screen-orientation-plus').value=s.screen_rotation??0;$('units').value=s.imperial?'imperial':'metric';$('temperature-units').value=s.temperature_fahrenheit===true?'fahrenheit':'celsius';$('speed-units').value=s.speed_knots===false?'system':'knots';$('auto-rotate').checked=s.auto_rotate!==false;
  for(let i=0;i<3;i++){for(const key of ['local','tracking']){const prefix=key==='local'?'':'tracking_';$(key+'-screen-'+i).checked=(s[prefix+'screen_enabled']||[true,true,true])[i];$(key+'-seconds-'+i).value=(s[prefix+'screen_seconds']||[8,6,6])[i];}}displayVisibility();
}
function displayBody(){return {display_theme:$('display-theme').value,...extendedScreenBody(),night_enabled:$('night-enabled').checked,night_start:$('night-start').value,night_end:$('night-end').value,night_behavior:$('night-behavior').value,night_brightness:Number($('night-brightness').value),clock_enabled:$('clock-enabled').checked,clock_permanent:$('clock-permanent').checked,clock_24h:$('clock-24h').checked,clock_date:$('clock-date').checked,clock_weekday:$('clock-weekday').checked,clock_seconds:$('clock-seconds').checked,clock_style:$('clock-style').value,clock_duration:Number($('clock-duration').value),tracking_radius_km:Number($('tracking-radius').value),tracking_show_other_aircraft:$('tracking-other-aircraft').checked,exclude_nearest_airport:$('exclude-nearest-airport').checked,show_aircraft_labels:$('show-aircraft-labels').checked,show_label_altitude:$('show-label-altitude').checked,show_radar_rings:$('show-radar-rings').checked,selected_card_expanded:$('selected-card').value==='expanded',show_airports:$('show-airports').checked,airport_categories:Array.from({length:7},(_,i)=>$('airport-category-'+i).checked),show_aircraft_trails:$('show-trails').checked,altitude_trail_colors:$('trail-colors').checked,auto_catalog_updates:$('auto-content-updates').checked,auto_asset_updates:$('auto-content-updates').checked,mode:$('device-mode').value,tracking_flight:$('tracking-flight').value.trim().toUpperCase().replace(/\s+/g,''),brightness:Number($('brightness').value),screen_rotation:$($('screen-orientation').hidden?'screen-orientation-plus':'screen-orientation').value.trim()===''?NaN:Number($($('screen-orientation').hidden?'screen-orientation-plus':'screen-orientation').value),imperial:$('units').value==='imperial',speed_knots:$('speed-units').value==='knots',temperature_fahrenheit:$('temperature-units').value==='fahrenheit',show_airline_logos:false,auto_rotate:$('auto-rotate').checked,screen_enabled:[0,1,2].map(i=>$('local-screen-'+i).checked),screen_seconds:[0,1,2].map(i=>Number($('local-seconds-'+i).value)),tracking_screen_enabled:[0,1,2].map(i=>$('tracking-screen-'+i).checked),tracking_screen_seconds:[0,1,2].map(i=>Number($('tracking-seconds-'+i).value))};}

// One in-memory draft; transient search text is not a device setting.
function draftSignature(){
  const transient=new Set(['city','networks','look-types-search','look-families-search','look-airlines-search','watch-search','display-preview-live','private-type','private-registration','private-png','private-replace']);
  const fields=[...$('settings').querySelectorAll('input,select'),$('language')].filter(n=>!transient.has(n.id)).map(n=>[n.id||n.value,n.type==='checkbox'?n.checked:n.type==='number'&&n.value!==''&&Number.isFinite(Number(n.value))?Number(n.value):n.value]);
  return JSON.stringify({watchlist:watchEntries.map(e=>[e.kind,e.key,e.label]).sort(),fields,favorites:Object.fromEntries(Object.entries(lookFavorites).map(([kind,values])=>[kind,[...values].sort()]))});
}
function confirmedSignature(signature){const value=JSON.parse(signature);for(const field of value.fields){if(['password','carto-key'].includes(field[0]))field[1]='';if(['carto-clear'].includes(field[0]))field[1]=false;}return JSON.stringify(value);}
function updateSaveState(){
  const dirty=savedSignature!==null&&draftSignature()!==savedSignature;
  $('save-bar').hidden=!(dirty||busy||saveUncertain);
  $('save').disabled=!current||savedSignature===null||(!dirty&&!saveUncertain)||busy||firmwareBusy||current.storage_error||!zones.length;
  $('save-state').textContent=t(busy?'Saving settings…':saveUncertain?'Save not confirmed. Your changes are kept.':'Unsaved changes');
  $('settings').setAttribute('aria-busy',String(busy));
}
for(const event of ['input','change','click'])$('settings').addEventListener(event,()=>queueMicrotask(updateSaveState));
window.addEventListener('beforeunload',event=>{if(savedSignature!==null&&(draftSignature()!==savedSignature||saveUncertain)){event.preventDefault();event.returnValue='';}});

$('settings').addEventListener('submit', async event => {
  event.preventDefault(); if (busy || firmwareBusy || savedSignature===null || (!saveUncertain&&draftSignature()===savedSignature)) return;
  if (!$('ssid').value) { showTab('connection'); message(t('Choose a Wi-Fi network or enter its name manually.'), true); return; }
  if (!$('latitude').value || !$('longitude').value || !$('location-name').value.trim()) { showTab('location'); message(t('Choose a place or enter its name and coordinates.'), true); return; }
  const body = {device_name:$('device-name').value.trim(),language:$('language').value,missing_reporting:$('missing-reporting').checked,ssid:$('ssid').value,open_network:$('open-network').checked,location_name:$('location-name').value.trim(),latitude:Number($('latitude').value),longitude:Number($('longitude').value),timezone:zones.find(z => z.name === $('timezone').value)?.rule ??'',timezone_name:$('timezone').value,provider:'adsb_lol'};
  const display=displayBody();
  const large=current?.product_id==='mini_800'||current?.product_id==='plus_1280',plus=current?.product_id==='plus_1280';
  if(large)display.show_radar_runways=$('show-radar-runways').checked;
  display.radar_prediction=$('radar-prediction').checked;
  const common=display.today_over_enabled||display.clock_enabled||(display.weather_enabled&&display.weather_rotate);
  const extra=common||(large&&display.sky_enabled&&display.sky_rotate);
  if(!display.screen_enabled.some(Boolean)&&!extra){showTab('display');message(t('Choose at least one screen for each mode.'),true);return;}
  if(display.mode==='tracking'&&!display.tracking_flight&&current?.mode!=='tracking'){$('tracking-flight').focus();message(t('Enter a flight number for Track a Flight.'),true);return;}
  for(const input of $('settings').querySelectorAll('input,select')) {
    if(!input.checkValidity()){
      if(!input.closest('#mode-settings'))showTab(input.closest('[role="tabpanel"]')?.id.slice(6)||'connection');
      for(let parent=input.parentElement;parent;parent=parent.parentElement)if(parent.tagName==='DETAILS')parent.open=true;
      if(input.closest('#rotation-settings'))$('rotation-settings').hidden=false;
      input.reportValidity();return;
    }
  }
  Object.assign(body,display,lookPreferencesBody());
  Object.assign(body,{radius_km:Number($('radius-km').value),map_touch_enabled:$('map-touch').checked,map_return_seconds:Number($('map-return').value),aircraft_selection:$('aircraft-selection').value,interest_enabled:$('interest-enabled').checked,show_special_highlights:$('special-highlights').checked,special_aircraft_priority:$('special-priority').value,look_outside_enabled:$('look-enabled').checked,look_outside_distance_km:Number($('look-distance').value),look_outside_altitude_m:Number($('look-altitude').value)});
  const altitudeRange=altitudeFilterBody();
  if(altitudeRange.altitude_filter_min_m>altitudeRange.altitude_filter_max_m){
    showTab('aircraft');message(t('Minimum altitude must not exceed maximum altitude.'),true);return;
  }
  Object.assign(body,altitudeRange);
  try{Object.assign(body,selectionBody());}catch(error){showTab('aircraft');$('special-customize').open=true;message(error.message,true);return;}
  if(current?.product_id==='mini_800'||current?.product_id==='plus_1280')for(const key of Object.keys(body))if(key.startsWith('look_outside_'))delete body[key];
  body.receiver_mode=$('receiver-mode').value;body.receiver_url=$('receiver-url').value.trim();
  const sources=$('flight-data-mode').value;
  body.adsb_enabled=sources!=='flarm';body.ogn_enabled=sources!=='adsb';
  body.flight_data_prefer_flarm=$('flight-data-priority').value==='flarm';
  body.ogn_source=$('ogn-source').value;body.ogn_protocol=$('ogn-protocol').value;
  body.ogn_receiver=$('ogn-receiver').value.trim();body.ogn_radius_km=Number($('ogn-radius').value);
  body.ogn_gliders=$('ogn-gliders').checked;body.ogn_other=$('ogn-other').checked;body.ogn_merge=$('ogn-merge').checked;
  body.radar_symbol_style=$('radar-style').value;
  body.map_style = $('map-style').value;
  if ($('carto-clear').checked) body.carto_api_key = '';
  else if ($('carto-key').value.trim()) body.carto_api_key = $('carto-key').value.trim();
  if ($('password').value) body.password = $('password').value;
  const submitted=draftSignature(),submittedPassword=$('password').value,submittedKey=$('carto-key').value,submittedClear=$('carto-clear').checked;
  busy=true;updateSaveState();
  try {
    const r=await post('/api/settings',body);
    savedSignature=confirmedSignature(submitted);saveUncertain=false;
    if($('password').value===submittedPassword)$('password').value='';
    if($('carto-key').value===submittedKey)$('carto-key').value='';
    if($('carto-clear').checked===submittedClear)$('carto-clear').checked=false;
    clearMapPreview();message(t(r.message));await refresh();
  }
  catch(e){saveUncertain=!e.status||e.status>=500;message(saveUncertain?'Save not confirmed. Your changes are kept. Reconnect and save again.':e.message,true);}
  finally{busy=false;updateSaveState();}
});
async function action(path, confirmation, body) {
  if (!window.confirm(confirmation)) return;
  try { message((await post(path,body)).message); } catch(e) { message(e.message,true); }
}
$('restart').addEventListener('click', () => action('/api/restart',t('Restart PlaneSlate now?'),{}));
$('reset').addEventListener('click', () => action('/api/reset',t('Clear saved Wi-Fi and device settings and restart setup?SD-card artwork and daily data will stay on the card.'),{confirm:'RESET'}));
async function copyLocalUrl(id){
  const text=$(id).textContent;if(!text.startsWith('http://'))return;
  try{
    if(navigator.clipboard?.writeText)await navigator.clipboard.writeText(text);
    else{
      const active=document.activeElement,input=document.createElement('textarea');input.value=text;input.className='copy-buffer';input.setAttribute('aria-hidden','true');document.body.append(input);input.select();
      const copied=document.execCommand('copy');input.remove();active?.focus({preventScroll:true});if(!copied)throw Error('copy');
    }
    $('copy-status').textContent=t('Address copied.');
  }catch{$('copy-status').textContent=t('Copy unavailable. Select the address and copy it manually.');}
}
for(const button of document.querySelectorAll('[data-copy-url]'))button.onclick=()=>copyLocalUrl(button.dataset.copyUrl);
(async () => {
  try { zones = await read('/timezones.json'); $('timezone').replaceChildren(new Option(t('Choose your timezone'),''));
    for (const zone of zones) $('timezone').append(new Option(zone.name.replaceAll('_',' '),zone.name));
  } catch(e) { message(e.message,true); }
  await refresh(true); refreshHealth(); networksFound([]); scanNetworks(); setInterval(() => { if (!busy && !contentBusy && !firmwareBusy && !privateLiveryUploading && !document.hidden) refresh(); },4000);
})();

let contentBusy=false;
let liveryInstallStarted = 0;
let liveryLastReceived = 0;
let liverySpeed = 0;
let liveryTimer;

function formatMB(bytes) {
  return (bytes / 1024 / 1024).toFixed(1) + ' MB';
}

function formatDuration(seconds) {
  if (!Number.isFinite(seconds) || seconds < 0) return '';
  const rounded = Math.ceil(seconds);
  if (rounded < 60) return rounded + ' s';
  const minutes = Math.floor(rounded / 60);
  const remaining = rounded % 60;
  return minutes + ' min ' + remaining + ' s';
}

async function liveryUpdate(op) {
  if(typeof privateLiveryUploading!=='undefined'&&privateLiveryUploading)return;
  if(typeof localContentUploading!=='undefined'&&localContentUploading)return;
  clearTimeout(liveryTimer);
  if(op==='check'||op==='install'){
    contentBusy=true;
    for(const id of ['livery-check','livery-install','firmware-check','firmware-install'])$(id).disabled=true;
  }
  try {
    if (op === 'install') {
      liveryInstallStarted = 0;
      liveryLastReceived = 0;
      liverySpeed = 0;
    }

    const signal=op==='status'&&typeof AbortSignal!=='undefined'&&typeof AbortSignal.timeout==='function'?AbortSignal.timeout(10000):undefined;
    const result = await post('/api/content-update', {op},signal);
    $('livery-last-success').textContent=result.last_success?new Date(result.last_success*1000).toLocaleString():'—';$('livery-progress').hidden=result.state!=='installing';$('livery-progress').value=result.bytes?100*result.received/result.bytes:0;

    contentBusy=['queued','checking','installing'].includes(result.state);
    renderContentChanges(result);
    if(contentBusy){$('firmware-check').disabled=true;$('firmware-install').disabled=true;}
    else if(!firmwareBusy)firmwareUpdate('status');
    const installed = result.installed_version && result.installed_version!=='null' ? result.installed_version : '';
    const latest = result.version && result.version!=='null' ? result.version : '';

    {
      $('livery-version-info').hidden = false;
      $('livery-installed-version').textContent = installed || t('No shared content version recorded.');
      $('livery-latest-version').textContent = latest || t('Check for updates to begin.');
    }

    const upToDate =
      result.state === 'available' &&
      installed &&
      latest &&
      installed === latest;

    if (upToDate) {
      $('livery-update-status').textContent = t('Up to date');

    } else if (result.state === 'available') {
      $('livery-update-status').textContent =
        t('Update available') +
        (result.bytes ?' · ' + formatMB(result.bytes) : '');

    } else if (result.state === 'installing') {
      const validating=result.phase==='verifying'||result.phase==='activating';
      const received = Number(result.received) || 0;
      const total = Number(result.bytes) || 0;
      if (!liveryInstallStarted) {
      liveryInstallStarted = performance.now();
    }
      const elapsed = Number(result.elapsed_ms) > 0
        ? Number(result.elapsed_ms) / 1000
        : (performance.now() - liveryInstallStarted) / 1000;

      if (elapsed > 0 && received > 0) {
        const currentSpeed = received / elapsed;

        if (liverySpeed === 0) {
          liverySpeed = currentSpeed;
        } else {
          liverySpeed = liverySpeed * 0.7 + currentSpeed * 0.3;
        }
      }

      liveryLastReceived = received;

      let progress =
        t(result.phase==='verifying'?'Verifying files…':result.phase==='activating'?'Activating files…':'Installing liveries and catalogs…') +
        (total
          ?' · ' + formatMB(received) + ' / ' + formatMB(total)
          : '');

      if (validating&&result.total_files)progress+=' · '+result.checked_files+' / '+result.total_files+' '+t('files');
      if (!validating&&liverySpeed > 0) {
        const speedMB = liverySpeed / 1024 / 1024;
        progress += ' · ' + speedMB.toFixed(2) + ' MB/s';

        if (total > received) {
          const remaining = (total - received) / liverySpeed;

          if (Number.isFinite(remaining)) {
            progress +=
              ' · ' +
              t('about') +
              ' ' +
              formatDuration(remaining) +
              ' ' +
              t('remaining');
          }
        }
      }

      $('livery-update-status').textContent = progress;

    } else {
      const messages = {
        queued: 'Waiting to access the SD card.',
        checking: 'Checking for updates…',
        installed: 'Liveries and catalogs successfully installed.'
      };

      const text = messages[result.state] || result.message || '';
      let summary = t(text);
      const elapsed = Number(result.elapsed_ms) / 1000;
      const received = Number(result.received);
      if (result.state === 'installed' && Number.isFinite(elapsed) && elapsed > 0 &&
          Number.isFinite(received) && received > 0) {
        summary += ' · ' + t('Duration') + ': ' + formatDuration(elapsed) +
          ' · ' + t('Average speed') + ': ' + (received / elapsed / 1024 / 1024).toFixed(2) + ' MB/s';
      }
      $('livery-update-status').textContent = summary;
    }

    $('livery-install').disabled =
      firmwareBusy || result.state !== 'available' || upToDate;
    $('livery-check').disabled=firmwareBusy||contentBusy||['queued','checking','installing'].includes(result.state);

    if (['queued','checking','installing'].includes(result.state)) {
      liveryTimer=setTimeout(() => liveryUpdate('status'), 1500);
    }else liveryTimer=setTimeout(() => {if(!document.hidden)liveryUpdate('status');},30000);

  } catch (error) {
    $('livery-update-status').textContent = error.status ? error.message : t('Connection interrupted. Reconnecting to update status…');
    liveryTimer=setTimeout(() => liveryUpdate('status'),2500);
  }
}
$('livery-check').onclick=()=>liveryUpdate('check');
$('livery-install').onclick=()=>liveryUpdate('install');
const firmwareDisabled = new Map();
let firmwareTimer;
function firmwareLock(locked) {
  firmwareBusy=locked;
  if(locked){
    for(const node of document.querySelectorAll('button,input,select')){
      if(!firmwareDisabled.has(node))firmwareDisabled.set(node,node.disabled);
      node.disabled=true;
    }
  }else{
    for(const [node,disabled] of firmwareDisabled)node.disabled=disabled;
    firmwareDisabled.clear();
    if(current)state(current);
  }
}
async function firmwareUpdate(op) {
  clearTimeout(firmwareTimer);
  if(op==='install'||op==='check')firmwareLock(true);
  try{
    const result=await post('/api/firmware-update',{op});
    const locked=['queued','checking','installing','verifying','rebooting'].includes(result.state);
    firmwareLock(locked);
    $('firmware-installed').textContent=result.installed_version||current.version;
    $('firmware-latest').textContent=result.version||'—';
    $('firmware-status').textContent=t(result.message)+(result.bytes&&result.state==='installing'?' · '+formatMB(result.received)+' / '+formatMB(result.bytes):'');
    $('firmware-progress').hidden=!locked;
    $('firmware-progress').value=result.bytes?100*result.received/result.bytes:0;
    $('firmware-install').disabled=locked||contentBusy||result.state!=='available';
    $('firmware-check').disabled=locked||contentBusy;
    if(locked)firmwareTimer=setTimeout(()=>firmwareUpdate('status'),1500);
  }catch(error){
    $('firmware-status').textContent=error.message;
    // A lost response is not evidence that installation stopped. Poll until device answers.
    if(firmwareBusy)firmwareTimer=setTimeout(async()=>{await refresh();return firmwareUpdate('status');},2500);
  }
}
$('firmware-check').onclick=()=>firmwareUpdate('check');
const autoFirmwareChecks=$('auto-firmware-checks');
if(autoFirmwareChecks)autoFirmwareChecks.onchange=async()=>{
  const checked=autoFirmwareChecks.checked,status=$('firmware-preference-status');
  firmwarePreferenceSaving=true;autoFirmwareChecks.disabled=true;status.hidden=false;
  try{
    await post('/api/settings',{auto_firmware_checks:checked});
    current.auto_firmware_checks=checked;
    status.textContent=t('Firmware preference saved.');
  }catch{
    autoFirmwareChecks.checked=!checked;
    status.textContent=t('Could not save the firmware preference.');
  }finally{
    firmwarePreferenceSaving=false;autoFirmwareChecks.disabled=false;
  }
};
$('firmware-install').onclick=()=>firmwareUpdate('install');
// The device owns automatic checking; opening this page only reads its status.
setTimeout(()=>{if(current)firmwareUpdate('status');},2000);

// Full catalogs stay in the browser; settings contain only selected ICAO/family codes.
const lookFavorites = {airlines:new Set(),types:new Set(),families:new Set()};
let lookCatalog, lookCatalogPromise, lookCategoryDefinitions=[];
const lookLimits = {airlines:64,types:64,families:16};
function lookPreferencesBody() {
  return {look_outside_mode:$('look-mode').value,
    look_outside_categories:[...document.querySelectorAll('.look-categories input:checked')].map(n=>n.value),
    ...Object.fromEntries(Object.entries(lookFavorites).map(([kind,values])=>['look_outside_'+kind,[...values]]))};
}
function fillLookPreferences(s) {
  $('look-mode').value = ['custom','any','type_airline'].includes(s.look_outside_mode)?'custom':'all';
  for(const kind of Object.keys(lookFavorites))lookFavorites[kind]=new Set(s['look_outside_'+kind]||[]);
  for(const input of document.querySelectorAll('.look-categories input'))input.checked=(s.look_outside_categories||[]).includes(input.value);
  for(const kind of Object.keys(lookFavorites))renderLookFavorites(kind);
  updateLookMode();
}
function updateLookMode() {
  const categories=document.querySelectorAll('.look-categories input:checked').length;

  const aircraft=categories+lookFavorites.types.size+lookFavorites.families.size, airlines=lookFavorites.airlines.size;
  $('look-selection-hint').textContent=t(!aircraft&&!airlines?'Without interests, Interesting still shows aircraft. Look Outside Custom selection shows no hints.':'Selected interests')+(aircraft+airlines?' · '+t('Aircraft interests')+': '+aircraft+' · '+t('Airlines')+': '+airlines:'');
  if($('look-picker').open)loadLookCatalog();
}
function renderLookFavorites(kind) {
  const target=$('look-'+kind+'-selected');target.replaceChildren();
  for(const code of lookFavorites[kind]){
    const row=lookCatalog?.[kind].find(v=>v.code===code), button=document.createElement('button');
    button.type='button';button.className='look-chip';button.textContent=(row?.label||code)+' ×';
    button.setAttribute('aria-label',t('Remove')+' '+(row?.label||code));button.disabled=firmwareBusy;
    button.onclick=()=>{lookFavorites[kind].delete(code);renderLookFavorites(kind);searchLook(kind);updateLookMode();};target.append(button);
  }
}
async function loadLookCatalog() {
  if(lookCatalog)return lookCatalog;
  if(lookCatalogPromise)return lookCatalogPromise;
  $('look-catalog-status').textContent=t('Loading offline catalog…');$('look-retry').hidden=true;
  lookCatalogPromise=read('/look-catalog.json').then(data=>{
    if(data.schema!==1||!['airlines','types','families'].every(k=>Array.isArray(data[k])))throw Error('catalog');
    lookCategoryDefinitions=data.categories||[];
    lookCatalog=Object.fromEntries(['airlines','types','families'].map(kind=>[kind,data[kind].map(row=>({
      code:row[0], label:row[1]+' · '+row[0], detail:kind==='families'?row[2].join(', '):row.slice(2).filter(Boolean).join(' · '),
      text:normalize(kind==='families'?row.slice(0,2).join(' '):row.filter(Boolean).join(' ')),
      codes:[row[0],...(kind==='airlines'?[row[2]]:[])].filter(Boolean).map(normalize)
    }))]));
    $('look-catalog-status').textContent=lookCatalog.airlines.length+' '+t('Airlines')+' · '+lookCatalog.types.length+' '+t('Aircraft types');
    for(const kind of Object.keys(lookFavorites)){renderLookFavorites(kind);searchLook(kind);}
    return lookCatalog;
  }).catch(()=>{$('look-catalog-status').textContent=t('Catalog unavailable. Your saved favorites are kept.');$('look-retry').hidden=false;return null;})
    .finally(()=>{lookCatalogPromise=null;});
  return lookCatalogPromise;
}
async function searchLook(kind) {
  const target=$('look-'+kind+'-results'), query=normalize($('look-'+kind+'-search').value.trim());
  if(!lookCatalog){await loadLookCatalog();if(lookCatalog)return searchLook(kind);return;}
  target.replaceChildren();
  if(!query){target.textContent=t('Type to search. Up to 20 matches are shown.');return;}
  const words=query.split(/\s+/).filter(Boolean), selected=lookFavorites[kind];
  const rows=lookCatalog[kind].filter(row=>!selected.has(row.code)&&words.every(word=>row.text.includes(word)));
  const rank=row=>row.codes.includes(query)?0:row.codes.some(code=>code.startsWith(query))?1:row.text.startsWith(query)?2:3;
  rows.sort((a,b)=>rank(a)-rank(b)||a.label.localeCompare(b.label));
  if(!rows.length){target.textContent=t('No matches. Try another name or code.');return;}
  for(const row of rows.slice(0,20)){
    const button=document.createElement('button'), label=document.createElement('strong'), detail=document.createElement('span');
    button.type='button';label.textContent=row.label;detail.textContent=row.detail;button.append(label,detail);
    button.disabled=firmwareBusy||selected.size>=lookLimits[kind];
    button.onclick=()=>{selected.add(row.code);renderLookFavorites(kind);searchLook(kind);updateLookMode();};target.append(button);
  }
  if(selected.size>=lookLimits[kind]){const note=document.createElement('p');note.textContent=t('Favorite limit reached. Remove a favorite to add another.');target.append(note);}
}
$('look-mode').onchange=updateLookMode;
for(const input of document.querySelectorAll('.look-categories input'))input.onchange=updateLookMode;
$('look-picker').ontoggle=()=>{if($('look-picker').open)loadLookCatalog();};
$('look-retry').onclick=()=>loadLookCatalog();
for(const kind of Object.keys(lookFavorites)){
  let debounce;
  $('look-'+kind+'-search').addEventListener('input',()=>{clearTimeout(debounce);debounce=setTimeout(()=>searchLook(kind),120);});
  $('look-'+kind+'-search').addEventListener('focus',()=>searchLook(kind));
}

$('look-category-help').ontoggle=async()=>{
  if(!$('look-category-help').open)return;
  const target=$('look-category-definitions');target.textContent=t('Loading offline catalog…');
  const catalog=await loadLookCatalog();target.replaceChildren();
  if(!catalog){target.textContent=t('Catalog unavailable. Your saved favorites are kept.');return;}
  for(const category of lookCategoryDefinitions){const p=document.createElement('p');p.textContent=t(category.label)+': '+category.types.join(', ');target.append(p);}
};

function renderContentChanges(result){
 const target=$('content-changes');target.replaceChildren();
 if(!['available','current'].includes(result.state))return;
 if(!result.changes_known){target.textContent=t('Detailed changes unavailable for the installed version.');return;}
 const labels={registrations:'Registrations',airlines:'Airlines',liveries:'Liveries',aircraft:'Aircraft'};
 for(const [key,label] of Object.entries(labels)){
  const counts=result.changes[key],line=document.createElement('p');
  line.textContent=t(label)+': '+counts.new+' '+t('new')+', '+counts.changed+' '+t('changed')+', '+counts.removed+' '+t('removed');
  target.append(line);
 }
}
setTimeout(()=>{if(current){firmwareUpdate('status');liveryUpdate('status');}},2500);

// Demand-only single-tile preview: no polling, prefetching or key persistence.
let mapPreviewRequest = 0, mapPreviewAbort = null, mapPreviewURL = '', mapPreviewExpiry = null;
function clearMapPreview() {
  ++mapPreviewRequest; mapPreviewAbort?.abort(); mapPreviewAbort = null;
  clearTimeout(mapPreviewExpiry); mapPreviewExpiry = null;
  if (mapPreviewURL) URL.revokeObjectURL(mapPreviewURL);
  mapPreviewURL = ''; $('map-preview-image').removeAttribute('src');
  $('map-preview').hidden = true; $('map-preview-status').textContent = '';
  $('map-preview-button').disabled = false;
}
function updateMapOptions(){$('carto-options').hidden=$('map-style').value==='osm';$('map-static-carto').hidden=$('map-style').value==='osm';}
async function previewMap() {
  clearMapPreview();
  const selected = $('map-style').value, key = $('carto-key').value.trim();
  if(!['osm','dark-matter','positron','voyager'].includes(selected))return;
  const useSaved=selected!=='osm'&&!key&&!!current?.carto_key_active;
  if (selected !== 'osm' && ((!useSaved&&(!key || !/^[A-Za-z0-9_-]{1,256}$/.test(key))) || $('carto-clear').checked)) {
    $('map-preview-status').textContent = t('Enter your CARTO key to preview this style.'); return;
  }
  const request = mapPreviewRequest, controller = new AbortController(); mapPreviewAbort = controller;
  // Preview the configured location; use Zurich only before a location is set.
  const lat = Math.max(-85.05112878,Math.min(85.05112878,Number($('latitude').value || 47.3769)));
  const lon = Math.max(-180,Math.min(180,Number($('longitude').value || 8.5417))), z = 10, n = 2 ** z;
  const x = Math.min(n-1,Math.floor((lon+180)/360*n));
  const y = Math.min(n-1,Math.max(0,Math.floor((1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)/2*n)));
  const osm = `https://tile.openstreetmap.org/${z}/${x}/${y}.png`;
  const variants = {'dark-matter':'dark_all',positron:'light_all',voyager:'voyager'};
  const url = selected === 'osm' ?osm : `https://basemaps.cartocdn.com/rastertiles/${variants[selected]}/${z}/${x}/${y}.png?key=${encodeURIComponent(key)}`;
  $('map-preview-button').disabled = true; $('map-preview-status').textContent = t('Loading map preview…');
  const timeout = setTimeout(()=>controller.abort(),useSaved?30000:8000);
  let fallback = false, fallbackReason='', lifetime = 3600000;
  try {
    async function tile(url,carto) {
      let response;
      // OSM requires a browser Referer; send only our origin, never a path/query.
      // CARTO keeps referrers disabled so its credential stays isolated.
      try {response=await fetch(url,{signal:controller.signal,cache:carto?'no-store':'default',credentials:'omit',referrerPolicy:carto?'no-referrer':'origin'});}
      catch {throw new Error(t('Map connection or browser access failed'));}
      if (!response.ok) throw new Error(t('Map tile request failed')+' (HTTP '+response.status+')');
      if (carto) {
        const policy = (response.headers.get('Cache-Control') || '').toLowerCase();
        const maximum = policy.match(/max-age\s*=\s*"?(\d+)/), age = Number(response.headers.get('Age') || 0);
        if (/no-store|no-cache/.test(policy)) throw new Error(t('Tile cannot be cached'));
        if (maximum) lifetime = Math.min(lifetime,Math.max(0,Number(maximum[1])-age)*1000);
        else if (response.headers.get('Expires')) lifetime = Math.min(lifetime,Math.max(0,Date.parse(response.headers.get('Expires'))-Date.now()));
        if (!Number.isFinite(lifetime) || lifetime <= 0) throw new Error(t('Expired tile'));
      }
      const image = await response.blob(); if (image.size > 512*1024 || image.type !== 'image/png') throw new Error(t('Invalid tile'));
      return image;
    }
    async function savedTile(){
      const start=await post('/api/map-preview',{op:'start',style:selected,z,x,y},controller.signal);
      if(!Number.isInteger(start.id)||start.id<1)throw Error(t('Map preview unavailable.'));
      for(let attempt=0;attempt<60;attempt++){
        const response=await fetch('/api/map-preview',{method:'POST',headers:{'Content-Type':'application/json','X-PlaneSlate-Request':current.request_key},body:JSON.stringify({op:'result',id:start.id}),signal:controller.signal,cache:'no-store',credentials:'same-origin',referrerPolicy:'no-referrer'});
        if(response.status===202){await new Promise(resolve=>setTimeout(resolve,500));continue;}
        if(!response.ok)throw Error(t('Map tile request failed')+' (HTTP '+response.status+')');
        const ttl=Number(response.headers.get('X-PlaneSlate-Preview-TTL'));
        if(!Number.isFinite(ttl)||ttl<=0||ttl>3600)throw Error(t('Expired tile'));
        lifetime=ttl*1000;const image=await response.blob();
        if(image.size>128*1024||image.type!=='image/png')throw Error(t('Invalid tile'));
        return image;
      }
      throw Error(t('Map preview unavailable.'));
    }
    let image;
    try { image = useSaved?await savedTile():await tile(url,selected !== 'osm'); }
    catch (error) { if (selected === 'osm' || controller.signal.aborted) throw error; fallback = true; fallbackReason=error.message; image = await tile(osm,false); }
    if (request !== mapPreviewRequest) return;
    mapPreviewURL = URL.createObjectURL(image); $('map-preview-image').src = mapPreviewURL;
    $('map-preview-carto').hidden = selected === 'osm' || fallback; $('map-preview').hidden = false;
    $('map-preview-status').textContent = fallback ?t('CARTO unavailable; showing OSM.')+' '+fallbackReason : '';
    if (selected !== 'osm' && !fallback) mapPreviewExpiry = setTimeout(clearMapPreview,lifetime);
  } catch (error) { if (request === mapPreviewRequest) $('map-preview-status').textContent = t('Map preview unavailable.')+' '+(fallbackReason||error.message); }
  finally { clearTimeout(timeout); if (request === mapPreviewRequest) $('map-preview-button').disabled = false; }
}
$('map-preview-button').addEventListener('click',previewMap);
for (const id of ['map-style','carto-key','carto-clear','latitude','longitude']) $(id).addEventListener('input',clearMapPreview);
$('map-style').addEventListener('change',updateMapOptions);
window.addEventListener('pagehide',clearMapPreview);
// The four selection blocks reuse the existing offline catalog and save bar.
let watchEntries=[],interestWeights=[13,13,13,13,12,12,12,12],specialAll=true,selectionImperial=false,watchRequest=0;
const specialLabels={special_livery:'Special Livery',historic:'Historic Aircraft',research:'Research / Prototype',rare:'Rare Aircraft',corporate:'Corporate Aircraft',government:'Government Aircraft',military:'Military'};
function redistributeWeights(weights,index,value){
  const next=weights.slice();next[index]=Math.max(0,Math.min(100,Math.round(value)));const remaining=100-next[index],others=weights.map((n,i)=>i===index?0:n),sum=others.reduce((a,b)=>a+b,0);
  const shares=others.map((n,i)=>({i,exact:i===index?0:remaining*(sum?n/sum:1/7)}));let assigned=next[index];
  for(const share of shares){if(share.i!==index){next[share.i]=Math.floor(share.exact);assigned+=next[share.i];}}
  const order=shares.filter(s=>s.i!==index).sort((a,b)=>(b.exact-Math.floor(b.exact))-(a.exact-Math.floor(a.exact))||a.i-b.i);
  for(let n=0;n<100-assigned;n++)next[order[n].i]++;return next;
}
function drawWeights(){for(let i=0;i<8;i++){const input=$('interest-weight-'+i),out=$('interest-value-'+i);if(input){input.value=interestWeights[i];out.textContent=interestWeights[i]+'%';}}$('interest-total').textContent='Total: '+interestWeights.reduce((a,b)=>a+b,0)+'%';}
function updateCustomInterests(){
  const active=$('custom-interests').checked&&$('device-mode').value!=='airport';
  $('interests-settings').hidden=!active;
  $('custom-interests').setAttribute('aria-expanded',String(active));
}
$('custom-interests').addEventListener('change',()=>{if($('custom-interests').checked)$('interest-enabled').checked=true;updateCustomInterests();updateSaveState();});
function fillSelection(s){
  interestWeights=Array.isArray(s.interest_weights)&&s.interest_weights.length===8?s.interest_weights.slice():[13,13,13,13,12,12,12,12];
  $('custom-interests').checked=typeof s.custom_interests==='boolean'?s.custom_interests:interestWeights.some((weight,i)=>weight!==[13,13,13,13,12,12,12,12][i]);
  updateCustomInterests();
  $('interest-sliders').replaceChildren();for(const [i,category] of (s.radar_categories||[]).entries()){
    const label=document.createElement('label'),out=document.createElement('output'),input=document.createElement('input');label.textContent=category.name;input.type='range';input.id='interest-weight-'+i;input.min=0;input.max=100;input.step=1;out.id='interest-value-'+i;label.htmlFor=input.id;
    input.oninput=()=>{interestWeights=redistributeWeights(interestWeights,i,Number(input.value));drawWeights();updateSaveState();};label.append(input,out);$('interest-sliders').append(label);
  }drawWeights();watchEntries=(s.watchlist||[]).map(e=>({...e}));renderWatchlist();
  if(s.legacy_selection&&(s.look_outside_categories?.length||s.look_outside_families?.length||((s.look_outside_types?.length||0)&&(s.look_outside_airlines?.length||0))))$('watch-status').textContent='Previous combined interests remain saved. Saving this form applies the new weights and watchlist.';
  $('special-enabled').checked=s.special_enabled!==false&&s.special_aircraft_priority!=='off';specialAll=s.special_category_mode!=='custom';
  $('special-options').replaceChildren();for(const category of s.available_special_categories||[]){const label=document.createElement('label'),input=document.createElement('input');label.className='check';input.type='checkbox';input.value=category;input.checked=specialAll||(s.special_categories||[]).includes(category);input.onchange=()=>{specialAll=false;specialCount();updateSaveState();};label.append(input,document.createTextNode(specialLabels[category]||category));$('special-options').append(label);}specialCount();
  $('altitude-filter-enabled').checked=s.altitude_filter_enabled===true;
  setAltitudeFilterUnits(s.imperial===true,s.altitude_filter_min_m??0,s.altitude_filter_max_m??20000);
  selectionImperial=s.imperial===true;setLookUnits(selectionImperial,s.look_outside_distance_km??8,s.look_outside_altitude_m??3000);
}
function specialCount(){const inputs=[...$('special-options').querySelectorAll('input')];$('special-count').textContent=inputs.filter(i=>i.checked).length+' / '+inputs.length+' selected';$('special-customize').hidden=!$('special-enabled').checked;}
function selectionBody(){const chosen=[...$('special-options').querySelectorAll('input:checked')].map(i=>i.value);if($('special-enabled').checked&&!specialAll&&!chosen.length)throw Error('Select at least one Special Aircraft category.');return {custom_interests:$('custom-interests').checked,interest_weights:interestWeights,watchlist:watchEntries,special_enabled:$('special-enabled').checked,special_category_mode:specialAll?'all':'custom',special_categories:chosen,special_aircraft_priority:$('special-enabled').checked?$('special-priority').value:'off',look_outside_distance_km:Number($('look-distance').value)*(selectionImperial?1.609344:1),look_outside_altitude_m:Number($('look-altitude').value)*(selectionImperial?.3048:1)};}
function renderWatchlist(){$('watch-selected').replaceChildren();for(const entry of watchEntries){const button=document.createElement('button');button.type='button';button.className='look-chip';button.textContent=entry.label+' · '+entry.kind+' · '+entry.key+' ×';button.onclick=()=>{watchEntries=watchEntries.filter(e=>e!==entry);renderWatchlist();searchWatch();updateSaveState();};$('watch-selected').append(button);}}
async function searchWatch(){const request=++watchRequest;const target=$('watch-results'),query=normalize($('watch-search').value.trim());target.replaceChildren();if(!query)return;
 const catalog=await loadLookCatalog();if(!catalog||request!==watchRequest)return;const results=[],exact=query.toUpperCase().replace(/\s/g,'');
 if(/^[A-Z0-9]{2,8}$/.test(exact))results.push({kind:'callsign',key:exact,label:exact+' · Exact Match'});
 const registration=exact.replaceAll('-','');if(/^[A-Z0-9]{2,16}$/.test(registration))results.push({kind:'registration',key:registration,label:exact+' · Exact Match'});
 for(const [kind,rows] of [['airline',catalog.airlines],['aircraft',catalog.types]])for(const row of rows)if(query.split(/\s+/).every(word=>row.text.includes(word)))results.push({kind,key:row.code,label:row.label,detail:row.detail,rank:row.codes.includes(query)?0:row.text.startsWith(query)?1:2});
 results.sort((a,b)=>(a.rank??3)-(b.rank??3)||a.label.localeCompare(b.label));for(const entry of results.filter(e=>!watchEntries.some(old=>old.kind===e.kind&&old.key===e.key)).slice(0,20)){
  const button=document.createElement('button');button.type='button';button.setAttribute('role','option');button.textContent=entry.label+' · '+entry.kind+' '+(entry.detail||'');button.disabled=watchEntries.length>=64;button.onclick=()=>{watchEntries.push({kind:entry.kind,key:entry.key,label:entry.label.slice(0,120)});renderWatchlist();searchWatch();updateSaveState();};target.append(button);
 }
 $('watch-search').setAttribute('aria-expanded',target.children.length?'true':'false');$('watch-status').textContent=watchEntries.length+' / 64 entries';
}
$('watch-search').addEventListener('input',searchWatch);$('watch-search').addEventListener('keydown',e=>{if(e.key==='ArrowDown'){$('watch-results').querySelector('button')?.focus();e.preventDefault();}});
$('special-enabled').onchange=()=>{specialCount();updateSaveState();};$('special-all').onclick=()=>{specialAll=true;for(const input of $('special-options').querySelectorAll('input'))input.checked=true;specialCount();updateSaveState();};
let altitudeFilterUnitFactor=1;
function setAltitudeFilterUnits(imperial,min,max){
  altitudeFilterUnitFactor=imperial?.3048:1;
  $('altitude-filter-min').value=Number((min/altitudeFilterUnitFactor).toPrecision(15));
  $('altitude-filter-max').value=Number((max/altitudeFilterUnitFactor).toPrecision(15));
  for(const label of document.querySelectorAll('.altitude-filter-unit'))label.textContent=imperial?'ft':'m';
}
function altitudeFilterBody(){
  return {
    altitude_filter_enabled:$('altitude-filter-enabled').checked,
    altitude_filter_min_m:Number($('altitude-filter-min').value)*altitudeFilterUnitFactor,
    altitude_filter_max_m:Number($('altitude-filter-max').value)*altitudeFilterUnitFactor
  };
}
$('units').addEventListener('change',()=>{
  const {altitude_filter_min_m:min,altitude_filter_max_m:max}=altitudeFilterBody();
  setAltitudeFilterUnits($('units').value==='imperial',min,max);
});
function setLookUnits(imperial,km,m){selectionImperial=imperial;const distance=$('look-distance'),altitude=$('look-altitude');distance.value=+(km/(imperial?1.609344:1)).toFixed(4);altitude.value=+(m/(imperial?.3048:1)).toFixed(2);distance.min=.5/(imperial?1.609344:1);distance.max=100/(imperial?1.609344:1);altitude.min=100/(imperial?.3048:1);altitude.max=15000/(imperial?.3048:1);distance.step=altitude.step='any';document.querySelector('label[for=look-distance]').textContent='Maximum Distance ('+(imperial?'mi':'km')+')';document.querySelector('label[for=look-altitude]').textContent='Maximum Altitude ('+(imperial?'ft':'m')+')';}
$('units').addEventListener('change',()=>{const km=Number($('look-distance').value)*(selectionImperial?1.609344:1),m=Number($('look-altitude').value)*(selectionImperial?.3048:1);setLookUnits($('units').value==='imperial',km,m);});

$('watch-results').addEventListener('keydown',e=>{if(!['ArrowDown','ArrowUp','Escape'].includes(e.key))return;const buttons=[...$('watch-results').querySelectorAll('button')],index=buttons.indexOf(document.activeElement);if(e.key==='Escape')$('watch-search').focus();else buttons[Math.max(0,Math.min(buttons.length-1,index+(e.key==='ArrowDown'?1:-1)))]?.focus();e.preventDefault();});

// System Health uses a separate redacted endpoint, never the private status JSON.
let healthBusy=false,healthNext=0,healthExport=null;
async function refreshHealth(op='status'){
  if(!current||healthBusy||contentBusy||firmwareBusy||document.hidden||!$('system-health').open)return;
  if(op==='status'&&(Date.now()<healthNext||$('panel-system').hidden))return;
  healthBusy=true;healthNext=Date.now()+15000;
  for(const id of ['health-refresh','health-audit','health-export'])$(id).disabled=true;
  $('health-message').textContent=op==='audit'?'Running system check…':'Reading device health…';
  try{
    const report=PlaneSlateHealth.validate(await post('/api/health',{op}));
    PlaneSlateHealth.render($('health-content'),report,{localNetwork:{ssid:current.ssid,address:current.address},onAction:target=>{
      const targets={connection:['connection','ssid'],location:['location','city'],display:['display','brightness'],updates:['system','livery-check'],restart:['system','restart']};
      const destination=targets[target];if(destination){showTab(destination[0]);$(destination[1])?.focus();}
    }});
    $('health-message').textContent=op==='audit'?'System check complete. No settings were changed.':'Status refreshed. Updates every 15 seconds while this tab is open.';
    if(op==='export'){
      healthExport=JSON.stringify(report,null,2);$('health-export-json').value=healthExport;$('health-preview').hidden=false;$('health-download').disabled=false;
      $('health-message').textContent='Preview ready. Nothing has been uploaded.';
    }
  }catch(error){$('health-message').textContent='System health could not load. Refresh to retry.';if(op==='export'){healthExport=null;$('health-download').disabled=true;}}
  finally{healthBusy=false;for(const id of ['health-refresh','health-audit','health-export'])$(id).disabled=false;}
}
$('health-refresh').addEventListener('click',()=>{healthNext=0;refreshHealth();});
$('system-health').addEventListener('toggle',()=>{if($('system-health').open){healthNext=0;refreshHealth();}});
$('health-audit').addEventListener('click',()=>refreshHealth('audit'));
$('health-export').addEventListener('click',()=>refreshHealth('export'));
$('health-close-preview').addEventListener('click',()=>{$('health-preview').hidden=true;$('health-export-json').value='';healthExport=null;$('health-download').disabled=true;});
$('health-download').addEventListener('click',()=>{
  if(!healthExport)return;
  const url=URL.createObjectURL(new Blob([healthExport],{type:'application/json'}));const link=document.createElement('a');
  link.href=url;link.download='planeslate-'+(current.product_id==='plus_1280'?'plus':current.product_id==='mini_800'?'mini':'micro')+'-diagnostics.json';link.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
});
setInterval(()=>refreshHealth(),15000);
const extendedScreenFields=[
 ['radar_label_mode','radar-label-mode','text','smart'],['sky_elevation','sky-elevation','number',30],
 ['statistics_logo_style','statistics-logo-style','text','tail'],
 ['sky_enabled','sky-enabled','check',false],['sky_rotate','sky-rotate','check',true],['sky_seconds','sky-seconds','number',15],['sky_bearing','sky-bearing','number',180],['sky_fov','sky-fov','number',120],['sky_distance_km','sky-distance','number',30],['sky_interactive','sky-interactive','check',true],['sky_compass','sky-compass-enabled','check',true],['sky_labels','sky-labels','check',true],['sky_guides','sky-guides','check',true],['sky_background','sky-background','check',true],
 ['weather_enabled','weather-enabled','check',true],['weather_rotate','weather-rotate','check',true],['weather_screen_seconds','weather-seconds','number',15],['weather_update_minutes','weather-interval','number',30],['weather_hourly','weather-hourly','check',true],['weather_sun','weather-sun','check',true],
 ['rain_radar_enabled','rain-radar-enabled','check',false],
 ['rain_radar_opacity','rain-radar-opacity','number',50],['rain_radar_color','rain-radar-color','number',2],
 ['today_over_enabled','today-over-enabled','check',false],['today_over_seconds','today-over-seconds','number',15],
 ['timeline_period','timeline-period','text','today'],['timeline_mode','timeline-mode','text','aircraft'],['history_days','history-days','number',7]
];
function loadExtendedScreens(s,plus){
 $('statistics-logo-options').hidden=!plus;
 $('mini-statistics-logo-option').hidden=s.product_id!=='mini_800';
 $('statistics-logos-enabled').checked=s.statistics_logos_enabled!==false;
 $('radar-label-options').hidden=!plus;$('sky-elevation-options').hidden=!plus;
 const large=plus||s.product_id==='mini_800';
 $('airport-map-options').hidden=!large;
 $('weather-settings').hidden=false;$('timeline-settings').hidden=!plus;
 $('sky-settings').hidden=!large;$('location-model-provider').hidden=!large;
 $('interest-matching-hint').textContent=t('Matching aircraft are preferred; other aircraft remain available.');
 for(const [key,id,type,fallback] of extendedScreenFields){const node=$(id),value=s[key]??fallback;if(type==='check')node.checked=value===true;else node.value=String(value);}
 $('rain-radar-opacity-value').value=$('rain-radar-opacity').value+'%';
 for(const key of ['sky','weather'])$(key+'-rotate').checked=$(key+'-enabled').checked&&$(key+'-rotate').checked;
 $('observer-elevation').value=s.observer_elevation_m??'';$('weather-api-key').value='';$('weather-clear-key').checked=false;$('weather-key-state').textContent=s.weather_key_active?'Subscription key saved. Leave blank to keep it.':'No subscription key saved.';
 setSkyUnits(s.imperial===true,s.sky_distance_km??30);updateSkyCompass();
}
function extendedScreenBody(){const body={};for(const [key,id,type] of extendedScreenFields){const node=$(id);body[key]=type==='check'?node.checked:type==='number'?Number(node.value):node.value;}
 if(displayProduct==='mini_800')body.statistics_logos_enabled=$('statistics-logos-enabled').checked;
 body.sky_distance_km=Number($('sky-distance').value)*(skyImperial?1.609344:1);
 body.observer_elevation_m=$('observer-elevation').value.trim()===''?null:Number($('observer-elevation').value);
 if($('weather-clear-key').checked)body.weather_api_key='';else if($('weather-api-key').value.trim())body.weather_api_key=$('weather-api-key').value.trim();return body;
}
let skyImperial=false;
function setSkyUnits(imperial,km){
 skyImperial=imperial;const unit=imperial?'mi':'km',factor=imperial?1.609344:1;
 $('sky-distance').value=String(Number((km/factor).toFixed(6)));$('sky-distance').min=.5/factor;$('sky-distance').max=100/factor;
 $('sky-distance-label').textContent='Maximum distance ('+unit+')';$('sky-distance-preset').value=[20,30,50].find(value=>Math.abs(value-km)<.0001)?.toString()||'custom';
 for(const option of ($('sky-distance-preset').options||[]))if(option.value!=='custom')option.textContent=Number((Number(option.value)/factor).toFixed(1))+' '+unit;
}
function updateSkyCompass(){
 const bearing=((Number($('sky-bearing').value)||0)%360+360)%360,fov=Number($('sky-fov').value)||120,rad=Math.PI/180;
 const point=a=>[100+70*Math.sin(a*rad),100-70*Math.cos(a*rad)];const start=point(bearing-fov/2),end=point(bearing+fov/2),needle=point(bearing);
 const path=fov===360?'M 100 30 A 70 70 0 1 1 100 170 A 70 70 0 1 1 100 30 Z':`M 100 100 L ${start[0]} ${start[1]} A 70 70 0 ${fov>180?1:0} 1 ${end[0]} ${end[1]} Z`;
 if(typeof $('sky-sector').setAttribute==='function'){$('sky-sector').setAttribute('d',path);$('sky-needle').setAttribute('x2',needle[0]);$('sky-needle').setAttribute('y2',needle[1]);}
 $('sky-bearing-slider').value=String(bearing);const names=typeof language!=='undefined'&&language==='de'?['N','NO','O','SO','S','SW','W','NW']:['N','NE','E','SE','S','SW','W','NW'];$('sky-direction').textContent=`${names[Math.round(bearing/45)%8]} · ${Math.round(bearing)}° · ${Math.round((bearing-fov/2+360)%360)}°–${Math.round((bearing+fov/2)%360)}°`;
}
function setSkyBearing(value){$('sky-bearing').value=String(((Math.round(value)%360)+360)%360);updateSkyCompass();$('sky-bearing').dispatchEvent(new Event('input',{bubbles:true}));}
function wireExtendedScreens(){
 $('sky-distance-preset').addEventListener('change',()=>{const value=$('sky-distance-preset').value;if(value!=='custom'){setSkyUnits(skyImperial,Number(value));$('sky-distance').dispatchEvent(new Event('input',{bubbles:true}));}});
 $('sky-distance').addEventListener('input',()=>{$('sky-distance-preset').value='custom';});
 $('units').addEventListener('change',()=>setSkyUnits($('units').value==='imperial',Number($('sky-distance').value)*(skyImperial?1.609344:1)));
 $('sky-bearing').addEventListener('input',updateSkyCompass);$('sky-fov').addEventListener('change',updateSkyCompass);$('sky-bearing-slider').addEventListener('input',()=>setSkyBearing(Number($('sky-bearing-slider').value)));
 for(const button of document.querySelectorAll('[data-bearing]'))button.addEventListener('click',()=>setSkyBearing(Number(button.dataset.bearing)));
 $('sky-compass').addEventListener('click',event=>{const box=$('sky-compass').getBoundingClientRect();if(box.width&&box.height)setSkyBearing(Math.atan2((event.clientX-box.left)/box.width-.5,.5-(event.clientY-box.top)/box.height)*180/Math.PI);});
 $('sky-compass').addEventListener('keydown',event=>{if(event.key==='ArrowLeft'||event.key==='ArrowRight'){event.preventDefault();setSkyBearing(Number($('sky-bearing').value)+(event.key==='ArrowRight'?5:-5));}});
}
wireExtendedScreens();
// LOCAL CONTENT SHA256 START
// Incremental SHA-256 also works on the device's ordinary HTTP origin, where
// browsers do not expose SubtleCrypto. The standard round constants are fixed.
class LocalContentHash {
 static K=[0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2];
 constructor(){this.h=new Uint32Array([0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19]);this.buffer=new Uint8Array(64);this.used=0;this.bytes=0;this.w=new Uint32Array(64);}
 block(block){
  const k=LocalContentHash.K;
  const r=(x,n)=>(x>>>n)|(x<<(32-n)),w=this.w;
  for(let i=0;i<16;i++)w[i]=(block[i*4]<<24)|(block[i*4+1]<<16)|(block[i*4+2]<<8)|block[i*4+3];
  for(let i=16;i<64;i++){const a=w[i-15],b=w[i-2];w[i]=(w[i-16]+(r(a,7)^r(a,18)^(a>>>3))+w[i-7]+(r(b,17)^r(b,19)^(b>>>10)))>>>0;}
  let [a,b,c,d,e,f,g,h]=this.h;
  for(let i=0;i<64;i++){const t1=(h+(r(e,6)^r(e,11)^r(e,25))+((e&f)^(~e&g))+k[i]+w[i])>>>0,t2=((r(a,2)^r(a,13)^r(a,22))+((a&b)^(a&c)^(b&c)))>>>0;h=g;g=f;f=e;e=(d+t1)>>>0;d=c;c=b;b=a;a=(t1+t2)>>>0;}
  for(const [i,v] of [a,b,c,d,e,f,g,h].entries())this.h[i]=(this.h[i]+v)>>>0;
 }
 update(bytes){this.bytes+=bytes.length;for(let i=0;i<bytes.length;){const n=Math.min(64-this.used,bytes.length-i);this.buffer.set(bytes.subarray(i,i+n),this.used);i+=n;this.used+=n;if(this.used===64){this.block(this.buffer);this.used=0;}}return this;}
 finish(){const bits=this.bytes*8,padding=new Uint8Array(this.used<56?64-this.used:128-this.used);padding[0]=128;const view=new DataView(padding.buffer);view.setUint32(padding.length-8,Math.floor(bits/4294967296));view.setUint32(padding.length-4,bits>>>0);this.update(padding);return Array.from(this.h,x=>x.toString(16).padStart(8,'0')).join('');}
}
async function localContentDigest(blob){const hash=new LocalContentHash();for(let at=0;at<blob.size;at+=1048576){hash.update(new Uint8Array(await blob.slice(at,at+1048576).arrayBuffer()));await new Promise(resolve=>setTimeout(resolve,0));}return hash.finish();}
// LOCAL CONTENT SHA256 END
let localContentUploading=false;
const localUploadButton=$('local-content-upload');
if(localUploadButton)localUploadButton.onclick=async()=>{
 if(localContentUploading||contentBusy||privateLiveryUploading)return;
 const file=$('local-content-package').files[0],status=$('local-content-status');let session='';
 if(!file||file.size>1024**3){status.textContent='Select a compatible .psu content package up to 1 GB.';return;}
 localContentUploading=true;localUploadButton.disabled=true;clearTimeout(liveryTimer);
 try{
  status.textContent='Checking local package …';const raw=new Uint8Array(await file.slice(0,2050).arrayBuffer()),end=raw.indexOf(10);if(end<0||end>2048)throw Error('Invalid content package.');
  const header=JSON.parse(new TextDecoder().decode(raw.subarray(0,end))),device=current.product_id,wire=device==='plus_1280'?'mini_800':['micro_480','micro_466','micro_240'].includes(device)?'micro_360':device;
  if(header.format!=='planeslate-content-v1'||header.product!==wire||header.airport_variant&&header.airport_variant!==(device==='plus_1280'?'plus':device==='mini_800'?'mini':'unsupported'))throw Error('This package is for a different PlaneSlate display.');
  const digest=await localContentDigest(file);const start=await post('/api/content-update',{op:'upload-start',bytes:file.size,sha256:digest});session=start.session;
  for(let offset=0;offset<file.size;offset+=3072){const bytes=new Uint8Array(await file.slice(offset,offset+3072).arrayBuffer()),hex=Array.from(bytes,x=>x.toString(16).padStart(2,'0')).join('');await post('/api/content-update',{op:'upload-chunk',session,offset,hex});status.textContent='Installing local package · '+Math.floor(100*Math.min(file.size,offset+bytes.length)/file.size)+'%';}
  status.textContent='Verifying and activating local files …';await post('/api/content-update',{op:'upload-finish',session});session='';status.textContent='Local catalog, liveries and airport maps installed.';
 }catch(error){status.textContent=error.message;if(session)await post('/api/content-update',{op:'upload-abort',session}).catch(()=>{});}
 finally{localContentUploading=false;localUploadButton.disabled=false;}
};

// PRIVATE LIVERY HELPERS START
function privateLiveryFilename(type,registration,types){
 const code=String(type).toUpperCase(),reg=String(registration).trim().toUpperCase();
 if(!types.some(row=>row.code===code))throw Error('Choose an aircraft type from the ICAO list');
 if(!/^[A-Z0-9][A-Z0-9+-]{0,31}$/.test(reg))throw Error('Enter a valid registration (letters, digits, hyphens or plus signs).');
 return code+'_'+reg+'.png';
}
function privateLiveryTypes(types,query){const text=String(query).trim().toLowerCase(),words=text.split(/\s+/).filter(Boolean),score=row=>row.code.toLowerCase()===text?0:row.code.toLowerCase().startsWith(text)?1:2;return types.filter(row=>words.every(word=>(row.label+' '+row.detail).toLowerCase().includes(word))).sort((a,b)=>score(a)-score(b));}
function privateTypeCode(value,types){const text=String(value).trim().toUpperCase();return types.find(row=>row.code===text||row.label.toUpperCase()===text)?.code||'';}
function privatePngInfo(bytes){
 const signature=[137,80,78,71,13,10,26,10];
 if(bytes.length<33||!signature.every((n,i)=>bytes[i]===n)||String.fromCharCode(...bytes.subarray(12,16))!=='IHDR')throw Error('Cannot read this PNG. Choose another image.');
 const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),width=view.getUint32(16),height=view.getUint32(20);
 if(!width||!height||width>8192||height>8192||width*height>16777216)throw Error('PNG dimensions are too large.');
 return {width,height};
}
async function uploadPrivateLivery(blob,metadata,digest,send,signal,progress=()=>{}){
 let session='',finishing=false;
 try{
  const start=await send('/api/private-livery',{op:'upload-start',...metadata,bytes:blob.size,sha256:await digest(blob)},signal);session=start.session;
  if(!session||start.filename!==metadata.type+'_'+metadata.registration+'.png')throw Error('Filename confirmation did not match.');
  for(let offset=0;offset<blob.size;offset+=3072){
   const bytes=new Uint8Array(await blob.slice(offset,offset+3072).arrayBuffer()),hex=Array.from(bytes,x=>x.toString(16).padStart(2,'0')).join('');
   const result=await send('/api/private-livery',{op:'upload-chunk',session,offset,hex},signal);
   if(result.offset!==offset+bytes.length)throw Error('Invalid private livery offset');progress('upload',Math.floor(100*(offset+bytes.length)/blob.size));
  }
  progress('finish',100);finishing=true;
  const result=await send('/api/private-livery',{op:'upload-finish',session},signal);session='';return result;
 }catch(error){
  if(session){try{await send('/api/private-livery',{op:'upload-abort',session});error.cancelConfirmed=true;}catch{error.saveMayHaveCompleted=finishing&&!Number.isInteger(error.status);}}
  throw error;
 }
}
// PRIVATE LIVERY HELPERS END
let privatePrepared=null,privatePreviewUrl='',privatePngGeneration=0,privateUploadController=null,privateTypes=null;
const privateForm=$('private-livery-form');
function privateFormState(){
 if(!privateForm)return;
 let filename='—';try{filename='custom/liveries/'+privateLiveryFilename(privateTypeCode($('private-type').value,privateTypes||[]),$('private-registration').value,privateTypes||[]);}catch{}
 const reg=$('private-registration').value.trim().toUpperCase();$('private-registration-error').textContent=reg&&!/^[A-Z0-9][A-Z0-9+-]{0,31}$/.test(reg)?t('Enter a valid registration (letters, digits, hyphens or plus signs).'):'';
 $('private-filename').textContent=filename;$('private-upload').disabled=privateLiveryUploading||!privatePrepared||filename==='—';
}
let privateTypeRows=[],privateTypeActive=-1;
function closePrivateTypes(){const input=$('private-type');$('private-type-suggestions').hidden=true;input.setAttribute('aria-expanded','false');input.removeAttribute('aria-activedescendant');privateTypeActive=-1;}
function choosePrivateType(row){$('private-type').value=row.label;$('private-type-error').textContent='';$('private-replace').checked=false;closePrivateTypes();privateFormState();$('private-type').focus();closePrivateTypes();}
function highlightPrivateType(index){privateTypeActive=index;const list=$('private-type-suggestions');Array.from(list.children).forEach((node,i)=>node.setAttribute('aria-selected',String(i===index)));const node=list.children[index];if(node){$('private-type').setAttribute('aria-activedescendant',node.id);node.scrollIntoView?.({block:'nearest'});}}
function renderPrivateTypes(){
 const input=$('private-type'),list=$('private-type-suggestions');list.replaceChildren();privateTypeRows=privateLiveryTypes(privateTypes||[],input.value).slice(0,30);privateTypeActive=-1;
 for(const row of privateTypeRows){const option=document.createElement('button');option.type='button';option.className='private-type-option';option.id='private-type-option-'+row.code;option.tabIndex=-1;option.setAttribute('role','option');option.setAttribute('aria-selected','false');option.textContent=row.label;option.onclick=()=>choosePrivateType(row);list.append(option);}
 list.hidden=!privateTypeRows.length||privateLiveryUploading;input.setAttribute('aria-expanded',String(!list.hidden));input.removeAttribute('aria-activedescendant');privateFormState();
}
async function preparePrivatePng(file){
 if(!file||file.size>16*1024*1024)throw Error('Choose a PNG file up to 16 MB.');
 const info=privatePngInfo(new Uint8Array(await file.slice(0,33).arrayBuffer()));
 const source=URL.createObjectURL(file),image=new Image();
 try{
  await new Promise((resolve,reject)=>{image.onload=resolve;image.onerror=()=>reject(Error('Cannot read this PNG. Choose another image.'));image.src=source;});
  if(image.naturalWidth!==info.width||image.naturalHeight!==info.height)throw Error('Cannot read this PNG. Choose another image.');
  const scale=Math.min(1,2048/info.width,2048/info.height),canvas=document.createElement('canvas');canvas.width=Math.max(1,Math.round(info.width*scale));canvas.height=Math.max(1,Math.round(info.height*scale));
  const context=canvas.getContext('2d');if(!context)throw Error('Cannot read this PNG. Choose another image.');context.drawImage(image,0,0,canvas.width,canvas.height);
  const blob=await new Promise(resolve=>canvas.toBlob(resolve,'image/png'));
  if(!blob)throw Error('Cannot read this PNG. Choose another image.');if(blob.size>4*1024*1024)throw Error('Prepared PNG exceeds the 4 MB limit.');
  return {blob,width:canvas.width,height:canvas.height};
 }finally{URL.revokeObjectURL(source);}
}
if(privateForm){
 privateForm.onkeydown=event=>{if(event.key==='Enter'&&['text','search'].includes(event.target.type))event.preventDefault();};
 privateForm.ontoggle=async()=>{if(!privateForm.open||privateTypes)return;
  $('private-status').textContent=t('Loading offline catalog…');
  try{const data=await post('/api/private-livery-types',{});if(data.schema!==1||!Array.isArray(data.types)||!data.types.every(row=>Array.isArray(row)&&/^[A-Z0-9]{1,4}$/.test(row[0])&&typeof row[1]==='string'))throw Error('Aircraft type list unavailable');
   privateTypes=data.types.map(row=>({code:row[0],label:row[1]===row[0]?row[0]:row[1]+' · '+row[0],detail:''}));$('private-type').disabled=false;privateFormState();$('private-status').textContent='';
  }catch(error){$('private-status').textContent=t(error.message);}
 };
 const typeInput=$('private-type'),suggestions=$('private-type-suggestions');
 typeInput.onfocus=()=>{if(privateTypes)renderPrivateTypes();};
 typeInput.oninput=()=>{$('private-replace').checked=false;$('private-type-error').textContent='';renderPrivateTypes();};
 typeInput.onblur=event=>{if(suggestions.contains(event.relatedTarget))return;closePrivateTypes();const code=privateTypeCode(typeInput.value,privateTypes||[]);if(code)typeInput.value=privateTypes.find(row=>row.code===code).label;else if(typeInput.value.trim())$('private-type-error').textContent=t('Choose an aircraft type from the ICAO list');privateFormState();};
 typeInput.onkeydown=event=>{if(event.key==='Escape'){event.preventDefault();closePrivateTypes();return;}if(event.key==='ArrowDown'||event.key==='ArrowUp'){event.preventDefault();if(suggestions.hidden)renderPrivateTypes();if(privateTypeRows.length)highlightPrivateType(privateTypeActive<0?(event.key==='ArrowDown'?0:privateTypeRows.length-1):(privateTypeActive+(event.key==='ArrowDown'?1:-1)+privateTypeRows.length)%privateTypeRows.length);}else if(event.key==='Enter'){event.preventDefault();if(!suggestions.hidden&&privateTypeRows.length)choosePrivateType(privateTypeRows[Math.max(0,privateTypeActive)]);}};
 $('private-registration').oninput=()=>{$('private-replace').checked=false;privateFormState();};
 $('private-png').onchange=async()=>{
  const generation=++privatePngGeneration;privatePrepared=null;
  $('private-replace').checked=false;
  if(privatePreviewUrl){URL.revokeObjectURL(privatePreviewUrl);privatePreviewUrl='';}$('private-preview').hidden=true;privateFormState();
  if(!$('private-png').files[0])return;$('private-status').textContent=t('Preparing private livery…');
  try{const prepared=await preparePrivatePng($('private-png').files[0]);if(generation!==privatePngGeneration)return;privatePrepared=prepared;privatePreviewUrl=URL.createObjectURL(prepared.blob);$('private-preview').src=privatePreviewUrl;$('private-preview').hidden=false;$('private-status').textContent=prepared.width+' × '+prepared.height+' · '+Math.ceil(prepared.blob.size/1024)+' KB';}
  catch(error){if(generation===privatePngGeneration)$('private-status').textContent=t(error.message);}
  privateFormState();
 };
 $('private-cancel').onclick=()=>privateUploadController?.abort();
 $('private-upload').onclick=async()=>{
  if(privateLiveryUploading||localContentUploading||contentBusy||firmwareBusy||!privatePrepared)return;
  const type=privateTypeCode($('private-type').value,privateTypes||[]),registration=$('private-registration').value.trim().toUpperCase(),prepared=privatePrepared,status=$('private-status');
  try{privateLiveryFilename(type,registration,privateTypes||[]);}catch(error){status.textContent=t(error.message);return;}
  const replace=$('private-replace').checked;privateLiveryUploading=true;privateUploadController=new AbortController();clearTimeout(liveryTimer);
  closePrivateTypes();for(const id of ['private-type','private-registration','private-png','private-replace'])$(id).disabled=true;
  $('private-upload').disabled=true;$('private-cancel').hidden=false;$('private-cancel').disabled=false;
  try{
   status.textContent=t('Uploading private livery…');
   const result=await uploadPrivateLivery(prepared.blob,{type,registration,width:prepared.width,height:prepared.height,replace},localContentDigest,post,privateUploadController.signal,(phase,percent)=>{status.textContent=t(phase==='finish'?'Checking and saving private livery…':'Uploading private livery…')+(phase==='finish'?'':' '+percent+'%');if(phase==='finish')$('private-cancel').disabled=true;});
   status.textContent=t(result.replaced?'Private livery replaced. Artwork refreshes automatically.':'Private livery saved. Artwork refreshes automatically.');
  }catch(error){status.textContent=error.saveMayHaveCompleted?t('Upload stopped. Check the saved livery before retrying.'):error.name==='AbortError'&&error.cancelConfirmed?t('Upload cancelled. Existing artwork is unchanged.'):t(error.message);}
  finally{privateLiveryUploading=false;privateUploadController=null;$('private-cancel').hidden=true;for(const id of ['private-type','private-registration','private-png','private-replace'])$(id).disabled=false;privateFormState();}
 };
}

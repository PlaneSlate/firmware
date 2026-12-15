"""Every persisted field has one defined card; navigation preserves one form."""
from collections import Counter
from html.parser import HTMLParser
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[1]
class Inventory(HTMLParser):
    def __init__(self):super().__init__();self.stack=[];self.ids=[];self.fields={};self.tabs=[];self.forms=0
    def handle_starttag(self,tag,attributes):
        a=dict(attributes)
        if a.get('id'):self.ids.append(a['id'])
        if tag=='form':self.forms+=1
        if a.get('role')=='tab':self.tabs.append(a['id'])
        if tag in ('input','select'):
            self.fields[a.get('id') or 'category:'+a['value']]=next((p.get('id') for t,p in reversed(self.stack) if t=='section' and p.get('id')),None)
        if tag not in ('input','meta','link','br','img'):self.stack.append((tag,a))
    def handle_endtag(self,tag):
        for i in range(len(self.stack)-1,-1,-1):
            if self.stack[i][0]==tag:self.stack=self.stack[:i];break

def test_complete_settings_destinations_and_unique_controls():
    html=(ROOT/'web/index.html').read_text(encoding='utf8')
    inventory=Inventory();inventory.feed(html)
    expected={}
    for card,ids in {
        'location':'city location-name latitude longitude timezone radius-km',
        'mode-settings':'device-mode tracking-flight tracking-radius tracking-other-aircraft',
        'aircraft-settings':'aircraft-selection custom-interests altitude-filter-enabled altitude-filter-min altitude-filter-max',
        'interests-settings':'interest-enabled look-types-search look-families-search look-airlines-search category:large category:business category:special category:helicopters category:balloons',
        'watchlist-settings':'watch-search',
        'special-settings':'special-enabled special-highlights special-priority',
        'look-settings':'look-enabled look-mode look-distance look-altitude',
        'language-settings':'language',
        'display-settings':'units temperature-units speed-units',
        'display-theme-settings':'display-theme',
        'display-preview-settings':'display-preview-live',
        'sky-settings':'sky-elevation sky-enabled sky-bearing sky-bearing-slider sky-fov sky-distance-preset sky-distance sky-interactive sky-compass-enabled sky-labels sky-guides sky-background observer-elevation',
        'weather-settings':'weather-enabled weather-interval weather-hourly weather-sun',
        'location-model-provider':'weather-api-key weather-clear-key',
        'timeline-settings':'timeline-period timeline-mode history-days',
        'radar-settings':'radar-label-mode show-aircraft-labels show-label-altitude show-radar-rings selected-card show-airports show-radar-runways radar-prediction rain-radar-enabled rain-radar-opacity rain-radar-color show-trails trail-colors map-touch map-return radar-style map-style carto-key carto-clear',
        'statistics-settings':'exclude-nearest-airport statistics-logos-enabled statistics-logo-style',
        'screen-settings':'auto-rotate',
        'brightness-settings':'brightness screen-orientation',
        'clock-settings':'clock-duration clock-style clock-permanent clock-24h clock-date clock-weekday clock-seconds',
        'night-settings':'night-enabled night-start night-end night-behavior night-brightness',
        'content-settings':'missing-reporting auto-content-updates local-content-package private-type private-registration private-png private-replace',
        'firmware-settings':'auto-firmware-checks',
        None:'device-name networks ssid password open-network receiver-mode receiver-url flight-data-mode flight-data-priority ogn-merge ogn-source ogn-protocol ogn-receiver ogn-radius ogn-gliders ogn-other',
    }.items():expected.update({id:card for id in ids.split()})
    expected.update({f"airport-category-{i}":"radar-settings" for i in range(7)})
    assert inventory.fields==expected
    assert inventory.forms==1
    assert html.index('class="connection"')<html.index('<form id="settings"')<html.index('id="mode-settings"')<html.index('class="settings-tabs"')
    assert all(count==1 for count in Counter(inventory.ids).values())
    assert inventory.tabs==['tab-location','tab-aircraft','tab-display','tab-connection','tab-system']
    app=(ROOT/'web/app.js').read_text(encoding='utf8')
    assert "showTab('device')" not in app
    assert "panel.hidden=name!=='location'" in app
    for key in ['screen_enabled','screen_seconds','tracking_screen_enabled','tracking_screen_seconds']:
        assert key in app
    for endpoint in ['/api/settings','/api/wifi-scan','/api/restart','/api/reset','/api/content-update','/api/firmware-update']:
        assert endpoint in app
    assert "savedSignature=draftSignature()" in app

def test_new_labels_are_in_existing_localization_dictionary():
    app=(ROOT/'web/app.js').read_text(encoding='utf8')
    for label in ['Location','Display','System','Aircraft Selection','Custom Interests','Units','Radar','Screen','Screen Rotation','Local access','Copy','Device information','Unsaved changes','Saving settings…','Save not confirmed. Your changes are kept.','No shared content version recorded.','Use current location','Current location','Timezone suggested from your browser. You can change it.']:
        assert re.search(re.escape('"'+label+'"')+r'\s*:',app),label

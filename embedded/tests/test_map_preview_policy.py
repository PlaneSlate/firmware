"""The real device response must permit the demand-only browser tile preview."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def test_preview_origins_and_blob_images_are_allowed_without_broadening_scripts():
    server = (ROOT / 'src/esp_setup.cpp').read_text(encoding='utf8')
    policy = re.search(r'Content-Security-Policy: ([^\\]+)', server).group(1)
    directives = dict(part.strip().split(' ', 1) for part in policy.split(';') if part.strip())
    assert set(directives['connect-src'].split()) == {
        "'self'", 'https://photon.komoot.io', 'https://basemaps.cartocdn.com', 'https://tile.openstreetmap.org'
    }
    assert set(directives['img-src'].split()) == {"'self'", 'blob:'}
    for name in ('default-src', 'script-src', 'style-src', 'form-action'):
        assert directives[name] == "'self'"
    for name in ('object-src', 'frame-ancestors', 'base-uri'):
        assert directives[name] == "'none'"
    app = (ROOT / 'web/app.js').read_text(encoding='utf8')
    assert 'https://basemaps.cartocdn.com/' in app
    assert 'https://tile.openstreetmap.org/' in app
    assert 'URL.createObjectURL(image)' in app

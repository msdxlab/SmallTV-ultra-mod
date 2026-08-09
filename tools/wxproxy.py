#!/usr/bin/env python3
"""wxproxy — plain-HTTP weather relay for the SmallTV clock face.

The ESP8266 can only just afford a modern TLS handshake: api.open-meteo.com does
not negotiate MFLN, so BearSSL must buffer the whole certificate record, and on a
device that also runs a web server, mDNS and a display that is a real squeeze.
This sidesteps it entirely — the PC does the HTTPS, the device does plain HTTP on
the LAN.

Point the device at it: web UI > Clock > Weather > Source = Webhook, URL
    http://<this-pc-ip>:8790/weather
The firmware appends ?lat=..&lon=..(&units=imperial), which this honours, and
returns the Open-Meteo JSON unchanged — same shape the direct path parses.

  python wxproxy.py                     # listen on 0.0.0.0:8790
  python wxproxy.py --port 9000
  python wxproxy.py --once              # fetch once, print, exit (smoke test)

License: WTFPL
"""

from __future__ import annotations

import argparse
import json
import logging
import sys
import threading
import time
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

# Deliberately stdlib-only. This is the one service the device connects *to*,
# so it needs an inbound firewall allowance — and Windows grants those per
# executable. The system Python is already allowed; a venv interpreter is a
# different path and would be silently blocked. No third-party imports means
# this runs on whichever interpreter is already permitted.

LOG_PATH = Path.home() / ".wxproxy.log"
DEFAULT_PORT = 8790
UPSTREAM = "https://api.open-meteo.com/v1/forecast"
# The device polls every 15 min by default; caching below that keeps a device
# reboot loop (or several devices) from hammering the upstream API.
CACHE_TTL = 300

log = logging.getLogger("wxproxy")

_cache: dict[str, tuple[float, bytes]] = {}
_lock = threading.Lock()


def fetch(lat: float, lon: float, imperial: bool) -> bytes:
    key = f"{lat:.4f},{lon:.4f},{int(imperial)}"
    now = time.time()
    with _lock:
        hit = _cache.get(key)
        if hit and now - hit[0] < CACHE_TTL:
            return hit[1]

    params = {
        "latitude": f"{lat:.4f}",
        "longitude": f"{lon:.4f}",
        "current": "temperature_2m,weather_code,is_day,relative_humidity_2m",
        "daily": "temperature_2m_max,temperature_2m_min",
        "forecast_days": "1",
        "timezone": "auto",
    }
    if imperial:
        params["temperature_unit"] = "fahrenheit"

    url = UPSTREAM + "?" + urllib.parse.urlencode(params)
    req = urllib.request.Request(url, headers={"User-Agent": "wxproxy/0.1"})
    with urllib.request.urlopen(req, timeout=20) as r:
        body = r.read()

    with _lock:
        _cache[key] = (now, body)
    return body


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802
        q = parse_qs(urlparse(self.path).query)
        try:
            lat = float(q.get("lat", ["0"])[0])
            lon = float(q.get("lon", ["0"])[0])
        except ValueError:
            self.send_error(400, "bad lat/lon")
            return
        imperial = q.get("units", [""])[0].lower().startswith("imp")

        if lat == 0 and lon == 0:
            self.send_error(400, "lat/lon required")
            return

        try:
            body = fetch(lat, lon, imperial)
        except Exception as e:
            log.warning("upstream failed: %s", e)
            self.send_error(502, "upstream failed")
            return

        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
        log.info("served %s -> %d bytes", self.path, len(body))

    def log_message(self, *a):
        pass


def main() -> int:
    ap = argparse.ArgumentParser(description="Plain-HTTP Open-Meteo relay for SmallTV")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=DEFAULT_PORT)
    ap.add_argument("--once", action="store_true", help="fetch once and print, then exit")
    ap.add_argument("--lat", type=float, default=52.3676, help="latitude for --once")
    ap.add_argument("--lon", type=float, default=4.9041, help="longitude for --once")
    args = ap.parse_args()

    fmt = logging.Formatter("[%(asctime)s] %(message)s", "%Y-%m-%d %H:%M:%S")
    log.setLevel(logging.INFO)
    for h in (logging.StreamHandler(sys.stdout), logging.FileHandler(LOG_PATH, encoding="utf-8")):
        h.setFormatter(fmt)
        log.addHandler(h)

    if args.once:
        body = fetch(args.lat, args.lon, False)
        doc = json.loads(body)
        print(json.dumps(doc.get("current", {}), indent=2))
        print(f"{len(body)} bytes")
        return 0

    srv = ThreadingHTTPServer((args.host, args.port), Handler)
    log.info("wxproxy on %s:%d -> %s", args.host, args.port, UPSTREAM)
    log.info("device URL: http://<this-pc-ip>:%d/weather", args.port)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())

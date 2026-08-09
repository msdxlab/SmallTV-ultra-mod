<div align="center">

<img src="assets/logo.svg" width="120" alt="SmallTV-ultra-mod">

# SmallTV-ultra-mod

[![build](https://github.com/msdxlab/SmallTV-ultra-mod/actions/workflows/build.yml/badge.svg)](https://github.com/msdxlab/SmallTV-ultra-mod/actions/workflows/build.yml)
[![license](https://img.shields.io/badge/license-WTFPL-blue)](LICENSE)
[![platform](https://img.shields.io/badge/platform-ESP8266%20%7C%20ESP32--C2%20%7C%20ESP32-1f6feb)](platformio.ini)
[![based on](https://img.shields.io/badge/based%20on-smalltv--mod%202.8.2-d97757)](https://github.com/giovi321/smalltv-mod)

</div>

Custom firmware for the **GeekMagic SmallTV** desk clock: a stock-style clock and
weather face, plus live **Claude Code** and **OpenAI Codex** usage meters, all
rotating on a carousel you configure from a web UI.

> Not affiliated with GeekMagic or Anthropic. This firmware replaces the stock
> firmware entirely.

## Built on smalltv-mod

This is a fork of **[giovi321/smalltv-mod](https://github.com/giovi321/smalltv-mod)**,
and nearly everything load-bearing is their work: the display core, the WiFi
manager and captive portal, OTA and the GitHub self-updater, the settings layer,
the ticker, the plane radar, the mascot animation, and the ESP8266 memory
discipline that makes TLS possible on this chip at all. **Thank you to
[@giovi321](https://github.com/giovi321)** for building it and for publishing it
under a licence that allows forks like this one.

If you only want the Claude meter, the ticker or the radar, use the upstream
project — it is the original and it is maintained. This fork exists to add a
Codex meter, a clock/weather face, and a combined dashboard on top of it.

Upstream release this is built on: **2.8.2**. Fork version: **1.0.0** (the web UI
shows both).

## What this fork adds

| Feature | Notes |
|---------|-------|
| **Codex usage screen** | 5-hour / 7-day OpenAI Codex windows, teal, fed by `POST /api/usage2`. Plans without a rolling 5-hour window (e.g. `prolite`) draw a single tall weekly card instead of a permanent 0% |
| **Clock + weather face** | Stock-style layout: city + country badge, device IP, two-tone `HH:MM`, condition box, seconds, date + weekday, temperature and humidity rows with fill bars |
| **Weather** | [Open-Meteo](https://open-meteo.com) — free, no API key. Fetched directly by the device over HTTPS, or through a plain-HTTP webhook (see `tools/wxproxy.py`) |
| **"Everything" dashboard** | One face carrying clock, weather and both meters. Each half tracks its own staleness, so one daemon stopping doesn't blank the rest |
| **Web UI password** | HTTP **Digest** auth on every config and OTA endpoint. The usage push endpoints stay open so the PC daemons keep working |
| **Hide from network browsers** | Optionally stop advertising `_http._tcp` over mDNS, so the device no longer appears by name on a shared network. `_clawdmeter._tcp` is kept, so the daemons still discover it |
| **Screen mirror** | A web UI tab that redraws whatever face is currently on the panel, from the values the device reports |
| **Weather diagnostics** | `/api/status` reports the last fetch stage and HTTP code — the device has no exposed UART, so this is the only way to see why a fetch failed |
| **More timezones** | 28 added, mostly Middle East, South/South-East Asia and Africa |
| **`tools/codexmeter.py`** | PC-side daemon that reads your Codex limits and pushes them to the device |
| **`tools/wxproxy.py`** | Plain-HTTP Open-Meteo relay, for when the ESP8266's TLS handshake is too tight |

## What this fork changes

| Change | Why |
|--------|-----|
| Meter bars use brand colours | Claude terra-cotta `#d97757`, Codex teal `#10a37f`, replacing the green→amber→red load gradient. A bar still turns **red at ≥90%**, because a nearly-exhausted window has to be visible at a glance |
| Repaint on value change, not on packet arrival | The daemons re-push the same numbers every minute; repainting each time made the screen flash continuously. Every screen now hashes the values it draws and repaints only when one moves |
| Banded partial redraw on the dashboard | Clock and meters clear only their own rectangle, so a minute tick no longer blanks the whole panel |
| SNTP arming | Upstream starts SNTP only when night mode needs it (it permanently fragments the heap). Extended to the clock and dashboard faces, which also need the time |
| Default mode | Carousel, with clock + Claude + Codex ticked; ticker and radar ship available but unticked |
| Weather TLS buffer | 5120-byte receive buffer and a contiguous-heap guard — Open-Meteo does not negotiate MFLN, so the full certificate record has to fit |
| Dashboard typography | Time 20% smaller with an AM/PM suffix; window labels smaller; the **reset countdown** larger, since "when do I get capacity back" is the actionable number |

## Screens

| Mode | Shows |
|------|-------|
| **Clock + weather** | Time, date, city, conditions, temperature, humidity |
| **Claude usage** | 5h / 7d windows, reset countdowns, animated mascot while idle |
| **Codex usage** | Codex windows, plan name, idle ring while waiting |
| **Everything** | All of the above on one face |
| **Ticker** / **Plane radar** | Unchanged from upstream |

Carousel rotates through whichever are ticked, with a configurable dwell.

## Install

Flashing is **two stages**: get upstream's firmware on the device first, then
update to this one. There is no shortcut — the stock updater will not accept a
full image on the SmallTV-ultra.

### Stage 1 — upstream smalltv-mod

Follow **[giovi321/smalltv-mod's flashing guide](https://github.com/giovi321/smalltv-mod/blob/main/docs/src/content/docs/getting-started/flashing.md)**.
On the **ultra**, the short version is:

1. The stock web console rejects the full firmware for lack of space, so flash
   the small **loader** image over stock OTA first.
2. Then flash the real firmware through the loader's `/update` page.
3. Join the `SmallTV-Setup` hotspot, open `http://192.168.4.1`, and give it your
   WiFi.

Confirm the device boots into smalltv-mod and its web UI answers before going on.

### Stage 2 — this fork

1. Download `smalltv-ultra-mod-firmware.bin` from
   [Releases](https://github.com/msdxlab/SmallTV-ultra-mod/releases).
2. Open the device's web UI → **Update** tab → upload the `.bin`.
3. It reboots into this firmware. Your settings survive; the new options take
   their defaults.

Export your config first (**Update** tab) if you want a way back.

Once installed, the device can self-update from this repository's releases.

### Building it yourself

```sh
pio run -e smalltv                 # ESP8266 / ESP-12F — the SmallTV and SmallTV-ultra
pio run -e smalltv_c2              # ESP32-C2 knockoff
pio run -e smalltv_esp32           # NM-TV-154
pio run -e smalltv_esp32_8mb       # SmallTV Pro
```

Artifact: `.pio/build/<env>/firmware.bin`.

> Only the **ESP8266** target is tested by this fork. The other three are
> inherited from upstream and should still build, but nobody here has run them
> on hardware.

## Feeding the meters

Both meters are fed by daemons on your PC. The device never talks to Anthropic or
OpenAI itself, and never sees a token.

| Meter | Daemon | Endpoint |
|-------|--------|----------|
| Claude | **[clawdmeter-daemon](https://github.com/giovi321/clawdmeter-daemon)** (upstream, unmodified) | `POST /api/usage` |
| Codex | `tools/codexmeter.py` (this repo) | `POST /api/usage2` |

### codexmeter

```sh
python tools/codexmeter.py --push                   # discover devices via mDNS
python tools/codexmeter.py --push-to 192.168.1.50   # or a fixed address
python tools/codexmeter.py --once                   # print one payload, exit
```

Needs `httpx` (and `zeroconf` for `--push` discovery) — the same dependencies
clawdmeter-daemon installs, so pointing it at that venv is the easy path.

It reads your Codex limits through the **Codex CLI's local app-server**
(`codex app-server`, JSON-RPC method `account/rateLimits/read`). That costs no
tokens and makes no model call. It does **not** call the Codex HTTP API directly:
`chatgpt.com/backend-api` sits behind a bot filter that rejects any client whose
TLS fingerprint isn't the real CLI's, regardless of headers or token. Your
credentials stay in `~/.codex/auth.json`, are used only by the CLI itself, and
are never read, logged or transmitted by this tool.

Payload contract, shared with the Claude meter:

```json
{ "s": 12, "sr": 142, "w": 16, "wr": 9876, "st": "allowed", "ok": true, "pl": "pro" }
```

`s`/`w` are the 5-hour and 7-day percentages, `sr`/`wr` the minutes until each
resets, `pl` the plan name. `s: -1` means the plan has no 5-hour window.

### wxproxy (only if direct weather fails)

The ESP8266 can just barely afford a modern TLS handshake. If the clock face
shows `weather n/a` and `/api/status` reports `wx.stage` other than `ok`, run the
relay instead — your PC does the HTTPS, the device does plain HTTP:

```sh
python tools/wxproxy.py            # listens on 0.0.0.0:8790
```

Then set **Clock → Weather → Source = Webhook**, URL `http://<pc-ip>:8790/weather`.
Stdlib only, no dependencies. Note this reverses the direction — the device
connects *to* your PC — so allow the port through your firewall.

### Keeping them running

On Windows, Task Scheduler works well: trigger **at logon** with a short delay,
plus a repeat every 5–15 minutes with *"do not start a new instance"*. A dead
daemon then restarts on the next tick and a healthy one is left alone.

## Web UI access

Set a username and password under **WiFi → Web UI access** and every settings
page, config backup and firmware update requires it. The two usage push
endpoints stay open, so the daemons keep working without credentials.

**Forgotten password:** power-cycle the device. For **2 minutes** after boot the
UI is unlocked, which is long enough to set a new one. That trade is deliberate —
it costs physical access, which is a far weaker threat than being locked out of a
glued-shut case.

Two honest limits: this authenticates callers but does **not** encrypt anything —
it is still plain HTTP on your LAN. And anyone who can reach the plug gets the
same 2-minute window you do.

## Credits

- **[giovi321/smalltv-mod](https://github.com/giovi321/smalltv-mod)** — the
  firmware this is built on. Everything good about the display, networking, OTA
  and settings layers is theirs.
- **[giovi321/clawdmeter-daemon](https://github.com/giovi321/clawdmeter-daemon)** —
  the PC daemon that feeds the Claude meter, used here unmodified.
- Original **Clawdmeter**:
  [HermannBjorgvin/Clawdmeter](https://github.com/HermannBjorgvin/Clawdmeter).
- Mascot frames from [claudepix](https://claudepix.vercel.app).
- Weather data from [Open-Meteo](https://open-meteo.com).

## License

[WTFPL](LICENSE), same as upstream — Do What The F*ck You Want To Public License.

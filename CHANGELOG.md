# Changelog

## AU 6.10.1 — 6 December 2026

- Read signal strength from the separate FM broadcast receiver. Radio bars and Studio's needle now update in broadcast mode, including with FM watch disabled.
- Show FM strength on a relative 0–12 scale; do not label it as calibrated dBm or audio volume.
- Cache FM reads once per second, refresh after tuning, and handle an unresponsive bus address.
- Log diagnostic replies in Studio's Console as well as Radio Settings.
- Package combined UV-32 Studio, cable flasher, firmware binary and SHA-256/CRC manifest in `dist/`.
- Public fork snapshot omits the owner's channel plan, service pairs and aliases. Public artifacts are rebuilt with synthetic RX-only memories, empty aliases and service/extended TX disabled. Local private artifacts are unchanged.
- Local build, FM register/meter tests, RF setup, pager stream, Studio packaging, importer and Bluetooth file checks pass. The new FM meter still needs live radio verification.

## AU 6.10.0 — 6 December 2026

- Port chip-specific startup and receive setup from the verified upstream 8.4c release attachment: detect 4819/FD6818-family versus 4829 hardware, configure bandwidth/audio appropriately and expose register diagnostics.
- Add Factory/Classic squelch and Normal/Low/High receive audio settings; recover unexpected main-chip resets during ordinary receive.
- Support both FM broadcast receiver addresses (0x60 and 0x22). FM broadcast audio is confirmed working by the user; their main radio chip is confirmed as 4829.
- Restore continuous single-frequency POCSAG reception. Remove active two-frequency scanning; retain bounded six-message history, aliases and alerts.
- Merge exact MURS simplex and 220–260 MHz experimental TX permissions into the normal service-TX bench build. GMRS stays blocked; RX-only flags, aviation and paging TX locks remain.
- Save changed settings when leaving the menu and correct semantic-version handling for Bluetooth updates.
- Keep per-radio PA, deviation and crystal calibration unchanged; these remain unmeasured.

## Earlier AU development — 3–6 December 2026

This section consolidates local development before the first fork snapshot; it does not imply separately published releases.

- Australian 175-memory profile covering UHF CB, repeater pairs, RFS fireground, marine, regional amateur, aviation and satellite receive entries, with per-channel mode and TX policy.
- R7-inspired interface, zones on the main menu, zone-relative channel numbering and zone/channel names. Rotary knob selects zones; CH up/down selects memories or VFO steps. Games removed; scope moved to page 2.
- Receive-only POCSAG decoder, configurable frequency/baud, compact RIC/agency/alias records, audible alerts and continuous reception with six-page history.
- Bluetooth pager telemetry and missed-message retrieval; Studio's message list retains up to 200 messages locally.
- Combined cable programming and Bluetooth remote/update page, virtual display, settings acknowledgements, IANA timezone selection, APRS callsign/SSID and microphone gain controls.
- Satellite preparation/location handling and Bluetooth transfer support. Microphone audio changes remain experimental and require on-air comparison; no RF calibration claim is made.
- Two-frequency pager scanning was tried in 6.9.4 and subsequently removed in 6.10.0. Historical design notes describe that superseded experiment.

## Upstream history


## 6.8
- **Fix:** the stack had only 412 bytes and needed up to 736, so it could overwrite text-message buffers, waypoints and the scan list (random garbled texts or freezes). It now has its own 4 KB.
- Typed VFO offsets are kept separately for VHF and UHF.

## 6.7
- Auto tone: the CTCSS tone a repeater sends is detected and used when you transmit.
- VFO auto offset from the band plan (2 m ±600 kHz, 440–445 MHz +5 MHz).
- Receive modes Auto / FM / NFM / AM.

## 6.6
- Type any repeater offset: hold `#` on the home screen. Saved per channel, live RX/TX preview, out-of-band shown in red.

## 6.5
- FM watch: FM radio pauses while someone talks on your other side, then resumes.

## 6.4
- `*` switches A/B from FM radio.

## 6.3
- Firmware update over Bluetooth (Link app → Update).

## 6.0 – 6.2
- Bluetooth settings page, automatic speed matching with the module, remote keypad, channel list and live status for the Link app.

## 5.x
- iPhone-style interface, S-meter app, Bluetooth, TEXT chat bubbles and chime, background text listening.

## 4.x
- New home screen and launcher, Pac-Man, Tetris, Flappy, compass, 12-hour clock with US time zones.

## 1.x – 3.x
- TEXT messaging between radios, word prediction, speech, APRS beacon, satellites, waypoints, range scanner, GPS.

## 0.x
- First builds: receive, transmit with band limits, channels, scan, FM broadcast, GPS.

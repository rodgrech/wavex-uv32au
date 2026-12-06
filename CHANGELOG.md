# Changelog

## Unreleased

- Optional Australian UHF CB voice policy for programmed NFM memories. Build with `WX_AU_CB=1 sh src/build.sh`. Physical PTT accepts simplex and assigned repeater pairs, with the low power setting and the existing TX timeout.
- The option excludes telemetry and unassigned slots, permits voice-only emergency channels 5 and 35 and leaves the default WaveX build policy unchanged. The frequency checks and power setting do not establish transmitter compliance.

- Add an opt-in, receive-only POCSAG app. Build with `WX_PAGER=1 sh src/build.sh`. The pager build omits Tetris to fit flash.
- Pager setup provides a single frequency, 512/1200/2400 baud, alphanumeric/numeric/tone-only decoding, bit order, polarity and eight editable RIC aliases. The app alerts on incoming pages and keeps six in session memory.
- Pager mode uses the receiver exclusively until you exit. Settings, alias edits and history are session data.
- With 8.5a the pager build does not fit yet (about 570 bytes over); it needs room freed before it can be built.

## 8.5a
- **Clearer sound: Settings → Sound.** **Clear** (the default) sets the radio chip's audio the way Baofeng's own firmware sets this chip: crisper receive, cleaner transmit audio, and the five **Mic** levels follow the factory's steps (level 3 is the factory level). **Classic** is the sound of 8.5. For radios whose chip reads 4829 (TOOLS → Registers, line 00); radios with the 4819 chip keep Classic for now.
- **Wide and narrow FM, transmit and receive, as the stock radio.** Settings → Receive is now **Settings → Modulation**: Auto, Wide FM, Narrow FM, AM, USB. **Narrow FM** now also transmits narrow (12.5 kHz filter and half the deviation), not only receives narrow. Channels marked NFM in a CHIRP list or the channel editor do the same.
- Channel editor ([wavexradio.com/channels](https://wavexradio.com/channels)): a **+ Built-in channels** button adds the 32 channels built into the firmware (NOAA, calling channels, GMRS, MURS, Marine 16, air guard) to your list before you send it.

## 8.5
- **My radio: the website talks to the radio.** Plug in the programming cable, leave the radio on its home screen and open [wavexradio.com/radio](https://wavexradio.com/radio): the radio opens the link by itself, no menu needed. It also works over Bluetooth (Chrome or Edge on Android, Windows, a Mac or a Chromebook). The page shows what is on the radio, reads the channel list back into the editor, downloads the Heard log as a spreadsheet file and saves a backup of the memory chip. What is sent this way stays on the radio through firmware updates.
- **Studio** ([wavexradio.com/studio](https://wavexradio.com/studio)): your own start-up picture, all 18 colours of the screen (with ready-made themes), your own start-up tune, roger beep and message chime, your call sign and a second line on the start-up screen, what the two side buttons do (pressed and held), and a reminder to say your call sign every 10 or 15 minutes. A look can be shared as a link. On the radio it is Settings → Colour → Studio. What you send stays on the radio through firmware updates; to go back to the normal WaveX look, open [wavexradio.com/radio](https://wavexradio.com/radio) and use **Remove → Studio**.
- **Repeaters without reflashing:** [wavexradio.com/repeaters](https://wavexradio.com/repeaters) sends up to 4000 repeaters (was 280) to the radio's memory chip.
- **Satellite passes without reflashing:** [wavexradio.com/satellites](https://wavexradio.com/satellites) works out the passes over you (up to 890 passes of up to 16 satellites) and sends them. **FM satellite uplink:** during a pass of a satellite that has an uplink, the talk button in SAT transmits on the uplink with its tone. Uplink and downlink are both corrected for Doppler.
- **Channels on the radio:** hold the lower side button for the channel menu: find a channel by typing its name, save the VFO as a channel, rename, delete, put it in a zone, show one zone only. 15 zones, named in the channel editor. Each channel can have its own receive mode and power (the Mode and Power columns of a CHIRP export are read).
- **Copy a radio:** in COUNTER, OK on a steady reading tunes the VFO to the radio keyed up next to you. Its tone or code follows from auto detect, and the radio offers to save it as a channel.
- **Find my group:** in TEXT, OK with nothing typed sends your GPS position. A radio that receives it shows how far away you are and in which direction (the coordinates, if it has no position of its own).
- **Beta builds:** when a test build is open, the flasher page says so and links to it.
- **Microphone:** louder by default, and **Settings → Mic** sets it from 1 (quiet) to 5 (loudest). New radios start at 4.
- **Tail cut** (Settings, was "Tail"): when On, a short 55 Hz turn-off tone goes out as you let go, so radios with tail elimination (STE, such as a Quansheng) shut without the noise burst. With CTCSS or DCS it sends the matching turn-off code. Off by default.
- **Receive:** when a strong signal ends, the speaker shuts at once instead of after 0.3 s of hang, so the other radio's noise burst is mostly cut off. Weak, fluttering signals keep the hang.
- **FM radio:** FM watch is Off by default, which makes FM broadcast sound cleaner (turn it On in Settings to have calls on your channel interrupt the music). Tuning takes three digits when the first is 8 or 9: **9 2 5** is 92.5, **1 0 1 5** is 101.5.
- **TX starts On after every flash.** Settings → TX → Off still holds until the next flash.
- Settings are saved as soon as you leave the Settings screen (thanks to lalcaraz), and two seconds after a change otherwise (was five).
- **P1 held:** dual watch on and off. **P2 held:** transmit power low, mid, high.
- COUNTER on 70 cm switches the receive path while it looks, and gives the radio back its set-up when closed.
- Pac-Man is back.
- Everything from 8.4c: both radio chips (4819 and 4829) set up as found, the chip set up again if it loses its set-up, and COUNTER reading correctly.
- The flasher no longer loads repeater lists and satellite passes with the firmware, and Setup → Memory backup is gone: the website does both, without a reflash.
- The link with the website and the layout of the memory chip are described in [docs/HARDWARE.md](docs/HARDWARE.md).

## 8.4c
- **Both radio chips.** UV-32s have one of two radio chips (TOOLS → Registers, line 00: 4819 or 4829). 8.4c sets up the one it finds; 4819 radios now hear properly. Settings → Chip can switch a 4819 radio back to the 8.4 set-up.
- If the radio chip ever loses its set-up, WaveX notices and sets it up again.
- COUNTER no longer reads about half of all frequencies 327.68 kHz low.
- The flasher page could write a repeater list saved by an older page over the radio chip's set-up, which left some radios silent. A saved list can no longer do that.
- Pac-Man was left out of 8.4c to make room.

## 8.4
- **1000 channels.** Lists longer than the firmware can hold now live in the radio's memory chip: up to 990 of your own plus the 10 built-in weather and satellite channels. Import a CHIRP export or a repeater directory CSV at [wavexradio.com/channels](https://wavexradio.com/channels), open **OK → TOOLS → Load channels** on the radio and click **Send to radio**. No reflash; every block is read back and checked. "Go back to the built-in list" on the same page removes it again.
- The list built into the firmware now holds 128 channels (the flasher fits 118 of yours plus the 10 built in), to make room. Longer lists go through Send to radio.
- Offsets typed on the radio and scan skips marked on the radio apply to the first 200 channels; channels after that use the offset and skip setting from the list.
- **Crystal trim:** each radio's own crystal correction is now read from its factory calibration and applied to every frequency, exactly as the original firmware does (up to ±4 ppm, about ±650 Hz at 162.55 MHz).
- NOAA on older BK4819 radios (issue #3): a separate **8.4 NOAA test** pre-release holds the receiver's gain control at its top step on those radios. Please report back on the issue.

## 8.3
- **Build your radio:** pick a preset (Full, Ham, Listen-only, Lite) or tick apps one by one at [wavexradio.com/build](https://wavexradio.com/build). The flasher writes your choices into the firmware as it loads it. Hidden apps are left off the app screen; RADIO, TEXT, GPS and SETUP stay in the dock.
- **Transmit choice:** ham bands and GMRS (the default), **listen only** (transmit locked off, Settings shows "Locked"), or, after a disclaimer, the radio's **factory transmit range** (136–174, 220–260, 400–520 MHz; Settings shows "Wide"). You are responsible for being licensed for every frequency you transmit on.
- **Radio check:** OK → TOOLS → Radio check sends a hardware report over the cable (radio chip, FM chip address, memory chip, battery, transmit mode, build). [wavexradio.com/check](https://wavexradio.com/check) reads it in Chrome or Edge, explains it and makes a ready-made GitHub issue.
- **Squelch hang time:** the squelch stays open about 0.3 s after a signal dips, so fluttering signals (weak repeaters, nets) no longer chop open and closed.
- **wavexradio.com** on the radio (bottom of Settings) and on the flasher page.
- The Bluetooth link now reports the right firmware version.
- The repeater list holds up to 280 repeaters (was 320), to make room for the above.
- Still open: NOAA weather on radios with the older BK4819 radio chip (issue #3). Coming in 8.4: 1000+ channels.

## 8.2
- **FM radio on older UV-32s** (no FCC ID on the label): their FM chip answers at its standard address instead of the one newer radios use. WaveX now checks both and uses the one that answers. Confirmed on two older radios.
- **Settings → TX: Off** makes the radio listen-only: the talk button and the talk line on the jack are ignored. Useful with earbud adapters that short the jack's talk contact.
- **FM radio signal bars:** the bars under the frequency now show the FM chip's own signal reading.
- **App menu wraps around:** Up on the top row goes to the page before (from the first page to the last), Down from the dock goes to the next page.
- **VOR ident:** adapts to the station's Morse speed, and the VOR tone no longer shows as a DTMF digit.
- The small and medium fonts no longer have the rarely used characters { | } ~ (they show as blank), to make room.
- Still open: NOAA weather on radios with the older BK4819 radio chip (issue #3).

## 8.1
- **Wide RX** (Settings → Wide RX): the VFO receives 14–660 MHz and 894–1850 MHz (the cell phone bands are skipped). Receive only, and weak far from the radio's own bands. Type `050000` for 50 MHz; above 1 GHz tune with Up/Down.
- **USB (single sideband) receive**: Settings → Receive → USB. Up/Down tune in 100 Hz steps.
- **Auto AM on the military air band** (225–400 MHz) as well as the civil air band.
- **1.25 m transmit (222–225 MHz), experimental.** Check your radio's 2nd harmonic (444–450 MHz) with an SDR before using it on air.
- **VOR ident**: tuned to 108–118 MHz, the station's Morse identifier is decoded and shown.
- **Audio**: the FM receive filters are set the stock way at start-up (less hiss and treble), and **Settings → Audio** (Normal / Low / High) sets the receive level so the volume knob has more room. High is the old level.
- **APRS frequency by region**: in the APRS app, `*` picks 144.390 (N America), 144.800 (Europe), 145.175 (Australia), 144.575 (New Zealand), 144.640 (Japan/China) or 145.570 (Brazil).
- **SCOPE waterfall** under the spectrum bars.
- **Antenna compare** in the S-meter app: OK saves antenna A, then the difference in dB is shown.
- **DMR tag**: "DMR" shows instead of FM when a signal comes in 30 ms bursts (experimental; DMR voice cannot be decoded).
- **TOOLS app**: Heard log (every signal that held the squelch a second or more, kept in the memory chip), Morse practice, Antenna test, Registers (read only).
- **RANGE app**: new bands 1.25 m and MilAir.
- Tested in an emulator only. Feedback welcome.

## 8.0
Includes 7.5, which was not released on its own.
- **CTCSS and DCS pages.** Settings → CTCSS and Settings → DCS replace Tone and Tone sq. Each page has **Receive** (the squelch opens only for that tone or code), **Transmit** (sent with the talk button), **Ch squelch** (channels listen for their own code) and **Auto detect** (auto tone / auto DCS on or off). Receive and transmit can differ. **#** turns a row off in one press; digits type a value (885 = 88.5 Hz, 023 = D023).
- **DCS on transmit fixed:** now sent with normal polarity, so scanners and other radios decode it.
- **Busy lock** (Settings): the talk button does nothing while someone is on the channel.
- **Tail** (Settings): a short tail tone when you let go (55 Hz for CTCSS, the 134.4 Hz turn-off code for DCS), so other radios close without a squelch burst. It also cuts off the tail from other radios.
- **VOX** (Settings): Off, or 1 (loud voice) to 5 (soft voice), using the radio chip's own voice detection.
- **CLOCK app:** stopwatch, and a countdown timer (1–99 min) that rings wherever you are; any key stops it.
- **COUNTER app:** reads the frequency of a radio keyed up close by.
- **Talk timer:** while you transmit, the screen counts down the time left before the 3-minute stop.
- **Caller ID** (Settings): shows the MDC1200 ID of whoever keys up. **DTMF** digits heard are shown on the home screen and in the DTMF app. **Auto DCS:** the DCS code a station sends is shown as `AD023`.
- **1750 Hz** (Settings): a half-second 1750 Hz burst at the start of each transmission, for repeaters that need one.
- The radio's speaker stays off while you transmit (no feedback).
- Checked on a real radio: the CTCSS/DCS pages, DCS on transmit, busy lock, tail, VOX, CLOCK, COUNTER, talk timer, 1750 Hz. Tested in an emulator only: caller ID, DTMF decoding, auto DCS.

## 7.4
- **DCS receive.** With Settings → Tone sq on, a channel with a DCS code only opens for that code, as for CTCSS tones.
- **DCS on the VFO.** Settings → Tone (was "CTCSS"): # switches between tones and the 104 DCS codes; or type one directly (885 = 88.5 Hz, 1000 = 100.0 Hz, 023 = DCS 023).
- **Roger** (Settings → Roger): Off, Beep (two short tones) or MDC (an MDC1200 PTT ID burst, as on Motorola radios). Settings → MDC ID: type your four-digit ID; saved when you leave Settings.
- DCS receive and the MDC1200 roger were tested on air.

## 7.3
The first public release since 6.8; it includes everything from 6.9 to 7.3.
- **Squelch like the stock radio.** A second squelch type, **Factory** (Settings → Sq), is now what a radio starts with: the radio chip decides from signal strength *and* noise, with the factory's thresholds for each band, so level 1–3 stays quiet on every band. The strength-only squelch of 6.8 is still there as **Classic**. Coming from 6.8, the squelch level is set to 2 once, because the same number is much tighter on the new scale.
- **The meter no longer shows noise as a signal** (Factory type). The S-meter app has a line with the numbers the chip works from (strength, noise, crackle, open or not).
- **REPEAT app:** the five repeaters closest to you by GPS with offset, tone, distance and direction; OK tunes it in. The flasher page loads the list from any CSV that has coordinates.
- **Transmit power:** Low / Mid / High now use the factory's default values (6.8's three steps were much weaker). GMRS channels 1–7 always use Low.
- **Battery saver** (Settings → Saver, off at first), **scan groups** (All, Ham, GMRS, Air, Other) and **skip with one key** while scanning, **key lock** (hold \*), **reverse** (hold Back), **NOAA weather alert** (experimental).
- Air band: AM now uses the factory's AM settings. Receive = AM keeps the old method.
- One screen font instead of two, which frees space.
- Flasher page: a clear one-way warning with a tick box, and "Save firmware file with my lists" for updates over Bluetooth.
- The clock starts on UTC until you set Settings → Zone.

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

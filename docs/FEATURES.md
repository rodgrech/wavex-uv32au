# WaveX features

Everything WaveX adds to the Baofeng UV-32, as of firmware 8.5a. Website: [wavexradio.com](https://wavexradio.com).

## Radio

- **Two sides, A and B.** `*` swaps. Each side remembers channel or VFO and its frequency. The side you are not on is shown in the lower card.
- **Channels and VFO.** Lower side button switches. Up to 1000 channels: the flasher loads up to 118 of your own from a CHIRP CSV export, and **Send to radio** at [wavexradio.com/channels](https://wavexradio.com/channels) puts up to 990 in the radio's memory chip. Typing a frequency in VFO that matches a saved channel jumps to it.
- **Channel menu (8.5).** Hold the lower side button: find a channel by typing its name on the keys, save the VFO as a channel, rename, delete, put the channel in one of 15 zones, show one zone only. Each channel can have its own receive mode and power.
- **Frequency entry.** Type 6 digits (e.g. `146520`). Tuning steps 5, 6.25, 12.5, 25 and 100 kHz (Back on the home screen cycles the step).
- **Modulation.** Settings → Modulation (8.5a; was Receive): **Auto** (AM in the air band 108–137 MHz with the factory's AM settings, FM elsewhere), **Wide FM**, **Narrow FM** (narrow receive filter and, from 8.5a, narrow transmit), **AM**, **USB**.
- **Sound (8.5a).** Settings → Sound: **Clear** sets the radio chip's audio and microphone steps the way Baofeng's own firmware does on the 4829 chip; **Classic** is the sound of 8.5.
- **Squelch 0–9** on P1/P2, **monitor**. **CTCSS** (50 standard tones) and **DCS** (104 standard codes): Settings → CTCSS and Settings → DCS each have Receive, Transmit, Ch squelch (channels listen for their own code) and Auto detect. Receive and transmit can differ; `#` turns a row off; digits type a value (885, 1000, 023).
- **Busy lock** (Settings): no transmitting while the channel is busy. **Tail** (Settings): 55 Hz / DCS turn-off tail when you let go, and other radios' tails are cut off. **VOX** (Settings): Off, 1–5. **1750 Hz** burst (Settings). **Caller ID** (Settings): MDC1200 IDs of stations heard.
- **Roger** (Settings → Roger): Off, Beep, or MDC1200 PTT ID with your own ID (Settings → MDC ID).
- **Two squelch types** (Settings → Sq). **Factory**, the default: the radio chip decides from signal strength and noise with the factory's thresholds for each band, the way the stock firmware does; level 1–3 is usual. **Classic**: by signal strength alone, as in 6.8.
- **S-meter** with S-units and dBm, plus a full-screen needle meter app with peak hold and a line of the chip's raw numbers (strength, noise, crackle, open or not). With the Factory squelch the home-screen meter shows nothing for noise.
- **Dual watch.** Watches the other side; a signal there switches you to it.
- **Scan** (`#`) through channels or VFO steps, with a **priority channel**. Settings → Scan picks a group: All, Ham, GMRS, Air or Other. While scanning, Up/Down moves on and **Back** leaves that channel out from now on (Settings → Skips brings them back).
- **Key lock.** Hold `*`. The talk button still works.
- **Battery saver** (Settings → Saver, off at first): after ten quiet seconds the receiver naps between short looks.
- **Weather alert** (Settings → WX alert, experimental): checks the strongest NOAA weather channel for the alert tone every few quiet seconds.
- **Activity log.** The last places a signal was heard are kept.

## New in 8.5a

| | |
|---|---|
| 🔊 **Sound** | Settings → Sound → **Clear**: crisper receive and transmit, microphone steps as the factory's (4829 radios). |
| 📶 **Wide / narrow** | Settings → Modulation → **Narrow FM** now transmits narrow too, as the stock radio. |

## New in 8.5

| | |
|---|---|
| 🔌 **My radio** | [wavexradio.com/radio](https://wavexradio.com/radio) talks to the radio over the cable (the radio opens the link by itself from its home screen) or Bluetooth: what is on it, the channel list read back into the editor, the Heard log as a spreadsheet file, a backup of the memory chip. |
| 🎨 **Studio** | [wavexradio.com/studio](https://wavexradio.com/studio): your own start-up picture, all 18 screen colours, start-up tune, roger beep, message chime, call sign on the start-up screen, what the side buttons do, an ID reminder. Settings → Colour → Studio. |
| 📡 **4000 repeaters** | Sent from [wavexradio.com/repeaters](https://wavexradio.com/repeaters) into the memory chip; no reflash. |
| 🛰 **Satellite passes and uplink** | [wavexradio.com/satellites](https://wavexradio.com/satellites) sends up to 890 passes. On the FM satellites the talk button in SAT transmits on the uplink with its tone, Doppler corrected. |
| 📚 **Channels on the radio** | Channel menu (hold the lower side button), 15 zones, a mode and power for each channel. |
| 📋 **Copy a radio** | COUNTER: OK on a steady reading tunes the VFO to the radio keyed up next to you and offers to save it. |
| 🧭 **Find my group** | TEXT: OK with nothing typed sends your GPS position; the others see distance and direction. |

## New in 8.4
| | |
|---|---|
| 📚 **1000 channels** | Send up to 990 channels (+10 built in) from [wavexradio.com/channels](https://wavexradio.com/channels) over the cable: **OK → TOOLS → Load channels**, then **Send to radio**. Kept in the radio's memory chip; no reflash. |
| 🎯 **Crystal trim** | The radio's own crystal correction from its factory calibration is applied to every frequency, as the original firmware does. |

## New in 8.3

- **Build your radio** at [wavexradio.com/build](https://wavexradio.com/build): presets Full, Ham (no games), Listen-only and Lite, or tick apps one by one. The flasher writes the choices into the firmware ("WXCF" block); hidden apps are left off the app screen, RADIO / TEXT / GPS / SETUP stay in the dock.
- **Transmit choice** in the build: ham bands and GMRS (default), listen only (locked; Settings → TX shows "Locked"), or the radio's factory transmit range after a disclaimer (136–174, 220–260, 400–520 MHz; Settings → TX shows "Wide").
- **Radio check** (TOOLS → Radio check): a hardware report over the cable once a second, read by [wavexradio.com/check](https://wavexradio.com/check).
- **Squelch hang time**: about 0.3 s, so fluttering signals stay open.
- Repeater list up to 280.

## New in 8.2

- **FM radio on older UV-32s** (no FCC ID on the label): the FM chip is found at either address.
- **Settings → TX: Off**: listen only; the talk button and the jack's talk line are ignored.
- **FM radio signal bars**, **app menu that wraps** (Up from the top row: page before; Down from the dock: next page), **VOR ident** fix.

## New in 8.1

- **Wide RX** (Settings): VFO receive 14–660 and 894–1850 MHz (cell bands skipped). **USB** receive (Settings → Modulation). Auto AM also on 225–400 MHz.
- **1.25 m transmit** (222–225 MHz, experimental: check the 2nd harmonic first). **VOR ident** decoded on 108–118 MHz.
- **Settings → Audio**: receive level Normal / Low / High. **APRS**: `*` picks the frequency for your region.
- **SCOPE** waterfall, **S-meter** antenna compare (OK saves antenna A), **DMR** tag on home, **TOOLS** app: Heard log, Morse practice, Antenna test, Registers.

## Repeaters

- **Typed offsets.** Hold `#` on the home screen (or Settings → Offset). Type the offset in kHz, Up = +, Down = −, OK saves. The screen shows the RX and TX frequency live, and the TX turns red if the result is outside the transmit limits.
- **Per channel.** Every channel keeps its own offset; `#` on the offset screen returns to the value from your channel list.
- **VFO auto offset.** With nothing typed, the VFO follows the band plan: 2 m pairs ±600 kHz, 440–445 MHz +5 MHz. A typed VFO offset is kept separately for VHF and UHF.
- **Reverse.** Hold Back on the home screen to listen on the repeater's input; hold it again to go back.
- **Nearest repeaters (REPEAT).** With a repeater list sent from [wavexradio.com/repeaters](https://wavexradio.com/repeaters) (any CSV with output and input frequency or offset, tone, call sign, latitude and longitude; up to 4000 FM repeaters on 2 m and 70 cm, kept in the memory chip), the app lists the five closest by GPS with offset, tone, distance and direction. P2 switches between all, 2 m and 70 cm; OK tunes it in on the VFO with offset and tone set. Typing a listed frequency on the VFO applies its offset and tone too.
- **Auto tone.** While a repeater is heard, the CTCSS tone it sends is measured and matched to the 50 standard tones. When you transmit on that frequency and the channel has no tone of its own, that tone is sent. Shown as `A` + tone on the info line (`T` = a tone you set).

## FM broadcast

- 87.5–108 MHz on the separate FM chip. Top side button or Settings → Mode.
- **FM watch** (Settings → FM watch, on by default): while the music plays, the radio chip keeps listening on your other side. When someone talks there, the music mutes and you hear them, with their channel name in green; the music returns about 2.5 s after they stop.
- `*` leaves FM radio and switches sides.

## Transmit

- Only while the talk button is held, only on: 144–148 MHz, 222–225 MHz (experimental), 420–450 MHz, GMRS 1–7 and 15–22, and the GMRS repeater inputs 467.550–467.725 MHz.
- Low, Mid or High power (Settings → TX power) with the factory's default values; GMRS channels 1–7 always use Low. 3-minute limit per press; the screen counts down the time left.
- Checked on the frequency actually transmitted (after offsets), so an offset can't take you out of band.

## Apps (OK on the home screen)

| App | What it does |
|---|---|
| SCOPE | Spectrum view around the current frequency. |
| HUNT | Signal hunter: strength of one frequency, big and live, for finding a transmitter. |
| SCAN | Scan the channel list. |
| REPEAT | The five repeaters nearest to you by GPS; OK tunes it in. |
| RANGE | Range scanner: sweeps a band over and over and lists where signals were found. |
| DUAL | Dual watch on/off. |
| FM | FM broadcast radio. |
| GPS | Position, altitude, speed, satellites, UTC and local time (US zones with automatic daylight saving). OK switches to a compass. |
| COMPASS | Direction of travel from GPS (while moving). |
| WAYPT | Six saved places with distance and direction from where you are. |
| SAT | Satellite passes (sent from wavexradio.com/satellites for your location): next passes, countdown, pointing, Doppler-corrected receive, and on the FM satellites transmit on the uplink with its tone. |
| APRS | Sends your GPS position as an APRS beacon on 144.390 MHz. |
| TEXT | Messages between radios with the radio chip's data modem: chat bubbles, delivery ticks, retries, new-message chime, optional spoken messages. OK with nothing typed sends your position. |
| DTMF | DTMF keypad; digits heard from other stations are shown too. |
| CLOCK | Stopwatch, and a countdown timer that rings anywhere. |
| COUNTER | Reads the frequency of a radio keyed up close by; OK copies it to the VFO. |
| SMETER | Needle S-meter. |
| PACMAN, TETRIS, SNAKE, FLAPPY | Games. |
| SETUP | Settings. |

## Bluetooth

- Settings → Bluetooth (first row): on/off, link status and speed, module name, and a live check of the module.
- **[Link app](../link.html)** for Chrome on a PC: frequency, S-meter, battery, GPS and status live; remote keypad; channel list; jump to a channel; send and receive TEXT messages; rename the module.
- **The website over Bluetooth (8.5):** channels, repeaters, satellite passes and Studio can be sent from wavexradio.com in Chrome on an Android phone or a laptop.
- **Firmware update over Bluetooth** (Link app → Update). The update routine runs from RAM, erases the first page first and writes it last, and checks the whole image with CRC32, so a cut-off update leaves the radio waiting for the cable instead of half-running.
- Protocol: [BLUETOOTH.md](BLUETOOTH.md).

## Look and feel

- iPhone-style cards and pills, 3×3 app launcher with a dock, status bar with clock, signal and battery.
- Colour themes, normal or large text, backlight timer, spoken feedback (Settings → Speak).
- Boot logo and jingle, or your own picture, colours and sounds from Studio (8.5).
- All settings saved to flash a few seconds after the last change.

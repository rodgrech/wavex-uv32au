<div align="center">

<img src="assets/wavex-logo.png" width="140" alt="WaveX logo">

# WaveX — custom firmware for the Baofeng UV-32

**A new operating system for a $30 handheld radio.** Typed repeater offsets, auto tone, FM radio that pauses when someone calls you, radio-to-radio texting, satellites, APRS, GPS, a spectrum scope, Bluetooth with a PC app, firmware updates over the air, and Pac-Man.

Flash it from your browser. No software to install. The factory loader is never touched.

[![Build](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)
![Version](https://img.shields.io/badge/firmware-8.5a-2EB7FF)
![Size](https://img.shields.io/badge/size-118%20of%20120%20KB-orange)
![MCU](https://img.shields.io/badge/MCU-Cortex--M0%20FT32F072-blue)
![License](https://img.shields.io/badge/license-GPL--3.0-green)
![Views](https://komarev.com/ghpvc/?username=uv32-wavex-wavex-uv32&label=views&color=8a2be2)
[![Discord](https://img.shields.io/badge/Discord-join%20the%20chat-5865F2?logo=discord&logoColor=white)](https://wavexradio.com/discord)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-buy%20us%20a%20coffee-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/wavexradio)

**[🌐 wavexradio.com](https://wavexradio.com)** · **[⚡ Flash it now](https://uv32-wavex.github.io/wavex-uv32/)** · **[🛠 Build your radio](https://wavexradio.com/build)** · **[🔌 My radio](https://wavexradio.com/radio)** · **[🎨 Studio](https://wavexradio.com/studio)** · **[🔵 Bluetooth Link app](https://uv32-wavex.github.io/wavex-uv32/link.html)** · **[📖 Features](docs/FEATURES.md)** · **[🛠 Hardware notes](docs/HARDWARE.md)** · **[📺 YouTube](https://www.youtube.com/@WaveX-Radio)**

**[▶ Watch the 2-minute video tour](https://www.youtube.com/watch?v=F-BQIUgBTlg)** · **[🎮 Try it in your browser](https://wavexradio.com/try)** · **[🩺 Radio check](https://wavexradio.com/check)** · **[💬 Discord](https://wavexradio.com/discord)** · **[☕ Support](https://ko-fi.com/wavexradio)**

<img src="screenshots/banner.png" alt="WaveX screens: home, apps, FM watch, auto tone, S-meter, settings">

</div>

> [!CAUTION]
> **One way only: there is no way back to the original Baofeng firmware.** No factory firmware file for the UV-32 is available to load back, and the radio cannot give a complete copy of its own. Once WaveX is on the radio it stays on WaveX (you can always load WaveX again, or a newer version). If you may ever want the original firmware back, **do not flash**.
>
> WaveX never writes the radio's first 4 KB (the update loader), so an interrupted flash can simply be repeated over the cable, but **you use this at your own risk**. Transmitting needs the right licence (amateur and/or GMRS). Read [Legal and safety](#legal-and-safety) before you key up.

---

## Why

The UV-32 has a big colour screen, GPS, Bluetooth, an FM broadcast chip and a capable radio chip, and the stock firmware uses very little of it. WaveX is written from scratch in C (no vendor code) for the radio's Cortex-M0, and squeezes everything into 120 KB.

## Highlights

| | |
|---|---|
| 🤫 **Squelch like the stock radio** | The radio chip decides from the signal *and* the noise, with the factory's own thresholds for each band. Level 1–3 stays quiet everywhere and the meter does not dance on noise. The older strength-only squelch is one setting away. |
| 📡 **Nearest repeaters** | REPEAT lists the five repeaters closest to you by GPS, with offset, tone, distance and direction. OK tunes it in with offset and tone set. Send any repeater list that has coordinates from [wavexradio.com/repeaters](https://wavexradio.com/repeaters): up to 4000, no reflash. |
| 🔁 **Repeaters, done right** | Hold **#** and type any offset (600, 5000, 1600 kHz…). Each channel keeps its own. On VFO the offset follows the band plan automatically (2 m ±600 kHz, 70 cm +5 MHz). **Hold Back** for reverse. |
| 🎵 **Auto tone** | While you hear a repeater, WaveX reads the CTCSS tone it sends and uses it when you transmit. Shown as `A100.0` on screen. |
| 📻 **FM watch** | Listen to FM radio; when someone talks on your other side (A/B), the music pauses, you hear them, and the music comes back when they stop. |
| 💬 **TEXT** | Short messages radio-to-radio using the radio chip's built-in data modem, with delivery ticks, chat bubbles and a chime. |
| 🛰 **Satellites** | [wavexradio.com/satellites](https://wavexradio.com/satellites) works out the passes for your location and sends them; the radio counts down, points you, follows Doppler, and transmits on the FM satellites' uplink with the right tone. |
| 🔌 **My radio** | Plug in the cable and open [wavexradio.com/radio](https://wavexradio.com/radio): the radio answers by itself. Channels (up to 1000, with zones), repeaters, satellite passes, the Heard log and a backup, all without reflashing. Also over Bluetooth from a phone. |
| 🎨 **Studio** | Your own start-up picture, every colour of the screen, your own start-up tune and roger beep, your call sign on the start-up screen, and what the side buttons do: [wavexradio.com/studio](https://wavexradio.com/studio). |
| 🧭 **Find my group** | One key sends your GPS position as a TEXT; the other radios show how far and which way. |
| 📍 **GPS, APRS, waypoints** | Position, speed, compass, US time zones with daylight saving, six saved waypoints with distance and direction, and an APRS position beacon (144.390 or your region's frequency). |
| 📈 **Spectrum scope, signal hunter, range scanner** | See activity across a band, hunt a transmitter by signal strength, sweep a band and list what was found. |
| 🔵 **Bluetooth + PC app** | Live S-meter, frequency and status on your PC, remote keypad, channel list, send and receive texts, and **firmware updates over Bluetooth**. Runs in Chrome; nothing to install. |
| 📟 **CTCSS, DCS and MDC1200** | Separate receive and transmit tones or DCS codes, auto detect, MDC1200 caller ID and roger, DTMF decoding, squelch tail elimination. |
| 🔋 **Everyday extras** | VOX, busy-channel lockout, talk timer, stopwatch and countdown timer, frequency counter, battery saver, scan groups with one-key skip, key lock, three power levels, 1750 Hz burst, NOAA weather alert (experimental). |
| 🎮 **Games** | Pac-Man, Tetris, Snake and Flappy. On a radio. |

Full list: **[docs/FEATURES.md](docs/FEATURES.md)**

<div align="center">
<img src="screenshots/repeaters.png" width="200"> <img src="screenshots/fm-watch.png" width="200"> <img src="screenshots/smeter.png" width="200">
</div>

## Flash it in 2 minutes

You need: a UV-32, its USB programming cable (Kenwood-style two-pin, CH340), and **Chrome or Edge on a computer** (they support Web Serial).

1. Close CHIRP if it's open, plug in the cable and turn the radio on.
2. Open **[the flasher](https://uv32-wavex.github.io/wavex-uv32/)** (or download `index.html` and open it from disk).
3. Tick the box under the warning (there is no way back to the original firmware), click **Start** and pick the port named **USB-SERIAL CH340**. The page puts the radio in update mode by itself; no buttons to hold. It takes about 15 seconds.
4. When the radio shows a frequency, click **Done** and unplug the cable (the speaker stays silent while the cable is in).

**After flashing, the rest is on the website (8.5):** leave the cable in and the radio on its home screen, and open [wavexradio.com/radio](https://wavexradio.com/radio). Channel lists of up to 1000 (import a CHIRP export or a repeater directory CSV at [wavexradio.com/channels](https://wavexradio.com/channels)), repeaters, satellite passes and Studio go into the radio's memory chip in seconds, without reflashing, and stay there through firmware updates.

Optional on the flasher page: your build (which apps, transmit choice) and your own channel list (up to 118) from a **CHIRP CSV export**.

**Already on WaveX 6.3 or newer?** Update without the cable: open the [Link app](https://uv32-wavex.github.io/wavex-uv32/link.html), connect over Bluetooth, go to **Update** and pick the new `index.html` or `.bin`. Coming from 6.8, your squelch level is set to 2 once, because the new squelch uses the stock radio's scale (Settings → Sq switches back to the old one).

**No way back to stock:** there is no factory firmware file for the UV-32 to load, so the radio stays on WaveX. The loader is never touched, so loading WaveX again always works over the cable.

## Keys at a glance

| Key | Home screen |
|---|---|
| 0–9 | type a frequency (VFO) or channel number |
| ▲ / ▼ | next / previous channel or step |
| **\*** | switch side A ⇄ B (also leaves FM radio) · **hold \*** lock the keys |
| **#** short | scan on/off · **hold #** type the repeater offset · while scanning, **Back** skips that channel from now on |
| P1 / P2 | squelch down / up |
| **hold Back** | reverse: listen on the repeater's input |
| OK | apps |
| Top side button | FM broadcast on/off |
| Lower side button | channels ⇄ VFO · **hold** the channel menu (find, save, rename, zones) |

## Build from source

```sh
sudo apt install clang lld llvm      # or: brew install llvm lld
cd src
python3 gen_chans.py                 # only if you edited channels.csv
sh build.sh                          # -> wavex-uv32.bin
```

The build is reproducible: with clang 18 (the one in Ubuntu 24.04), `src/` builds byte-for-byte into `firmware/wavex-uv32-8.5a.bin`. GitHub Actions builds every push and compares the result with that file.

How it fits: plain C, no libraries, no hardware divide (Cortex-M0), `clang -Oz`, linked at `0x08001000` behind the factory loader. Every radio-chip register sequence was worked out by reading what the factory program writes; see **[docs/HARDWARE.md](docs/HARDWARE.md)**.

## Status

| | |
|---|---|
| ✅ Confirmed on a real radio | Receive, screen, keys, both squelch types and the meter, scan, transmit, FM broadcast, GPS, TEXT between radios, speech, Bluetooth link (9600 baud) and the PC app, update over Bluetooth, the REPEAT list with a GPS fix, DCS receive and the MDC1200 roger (7.4), CTCSS/DCS pages, busy lock, tail, VOX, CLOCK, COUNTER, talk timer, 1750 Hz (8.0); 1.25 m transmit, USB, audio level, waterfall, Heard log, Morse (8.1); FM radio on older radios (8.2); a 243-channel list sent from the website and scanned (8.4); 8.5 on a 4829 radio: receive, transmit, Mic levels, Tail cut, FM radio, saving settings, P1/P2 holds, Studio picture and colours (kept through a reflash); 8.5a on a 4829 radio: Clear sound, microphone steps, narrow FM transmit and receive |
| 🧪 Tested in an emulator only (feedback welcome) | The new Low / Mid / High power values (not measured), battery saver, scan groups and skip, key lock, reverse, weather alert, air-band AM, tuning in a repeater from REPEAT, FM watch, typed/auto offsets, auto tone, NFM, MDC1200 caller ID, DTMF decoding, auto DCS; Wide RX, VOR ident, APRS region, antenna compare, DMR tag (8.1); TX off, FM radio bars, wrapping app menu (8.2); build choices, radio check (8.3); lists up to the full 1000 channels, crystal trim (8.4) |

If you try something from the second row, please [open an issue](../../issues/new/choose) with what happened.

## Legal and safety

- **By default, transmit is locked in the firmware** to: 144–148 MHz, 222–225 MHz (experimental), 420–450 MHz (US amateur), GMRS channels 1–7 and 15–22 and the eight GMRS repeater inputs, 3 minutes per press. Everything else is receive-only. The limits are checked on the frequency you actually transmit on (after the offset). Power is Low, Mid or High (Settings → TX power); GMRS channels 1–7 always use Low. The power values are the factory's defaults; real output differs from radio to radio and has not been measured.
- **Build choices (8.3):** a build can instead be **listen only** (transmit locked off), or, only after the user accepts a disclaimer in the builder and again in the flasher, use the radio's **factory transmit range** (136–174, 220–260, 400–520 MHz). Settings → TX shows "Locked" or "Wide". The UV-32's FCC grant ([2AJGM-NA32UV](https://fccid.io/2AJGM-NA32UV)) covers Part 15 only (receive and Bluetooth); it is sold as an amateur radio, and it is not certified for MURS, FRS, business or public-safety services. If you choose the factory range, you alone are responsible for being licensed and authorised for every frequency you transmit on.
- You need an **amateur licence** for the ham bands and a **GMRS licence** for GMRS (US). Check your own country's rules.
- Changing the firmware of a radio may affect its equipment certification for some services. That's your call; know your rules.
- No warranty. Not affiliated with or endorsed by Baofeng.

## Community and support

- **[💬 Discord](https://wavexradio.com/discord)**: live help, setups, feature ideas and release news.
- **[🗺 Roadmap](https://wavexradio.com/roadmap)**: see what's being built and vote on what comes next.
- **[☕ Ko-fi](https://ko-fi.com/wavexradio)**: WaveX is free and stays free. Tips pay for test radios and hosting so new radios get tested on real hardware.

## Contributing

Issues and pull requests are welcome, especially reports from real radios. Good first ideas: reading each radio's own calibration from its memory chip, narrow-FM transmit for narrow repeaters.

## License

GPL-3.0, see [LICENSE](LICENSE). Screen fonts are rendered from DejaVu fonts (Bitstream Vera / DejaVu licence).

<div align="center">

⭐ **If WaveX is useful to you, a star helps other UV-32 owners find it.**

[💬 Join the Discord](https://wavexradio.com/discord) · [☕ Buy us a coffee](https://ko-fi.com/wavexradio)

</div>

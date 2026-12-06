# WaveX UV-32 AU — 6.10.1

Experimental Australian firmware and UV-32 Studio for the **analogue Baofeng UV-32**. This is a development fork of [WaveX](https://github.com/uv32-wavex/wavex-uv32), with selected fixes from the upstream 8.4c release. It is not firmware for the DM32-UV or RT3S.

## Download and install

Download [UV-32 Studio](dist/uv32-studio.html) using GitHub's **Download raw file** control, then open the saved HTML in Chrome or Edge. It combines the cable flasher and Bluetooth remote/update interface and includes the 6.10.1 firmware. Bluetooth firmware updates require a compatible WaveX installation; use the cable for initial installation or recovery.

- [Firmware binary](dist/wavex-au-6.10.1-public-example-pocsag.bin)
- [Standalone cable flasher](dist/wavex-au-6.10.1-public-example-pocsag.html)
- [Build manifest and checksums](dist/wavex-au-6.10.1-manifest.json)
- [Changelog](CHANGELOG.md)

These are development artifacts, not a claim of a stable public release. The retained factory loader permits compatible custom firmware recovery over cable; it does not contain a stock firmware backup. This project has no verified stock recovery image.

## Current features

- Up to 200 channel memories with zones, zone-relative numbering, large channel names and an R7-inspired interface. The rotary knob selects zones; CH up/down selects channels or VFO steps.
- Continuous **single-frequency**, receive-only POCSAG decoding, six-message radio history, alias support and audible page alerts. Default: 148.5875 MHz, 512 baud. Paging does not simultaneously receive ordinary voice channels.
- Studio over cable or Bluetooth: programming, remote keys, virtual display, messages, settings acknowledgements and firmware updates. Settings include IANA timezone selection, APRS identity, microphone level and pager frequency.
- Chip-specific 4819/4829 receive setup, factory/classic squelch, receive audio levels and register diagnostics; FM receiver address fallback.
- Broadcast FM signal meter on the radio and in Studio, shown as relative strength rather than calibrated dBm.

The public package uses `AU_SERVICE_TX=0 AU_EXTENDED_TX=0` and RX-only example memories. It includes no personal service frequency pairs or pager aliases. The source retains the optional experimental service/MURS/220 TX policy; GMRS remains blocked. Software permissions do not establish legal authorisation, type approval, supported output power or measured RF performance. PA calibration, TX deviation and microphone audio need further hardware testing. Aviation and flagged RX-only memories cannot transmit; paging disables TX.

## Build from source

On Linux/WSL install clang, lld, llvm, gcc, Python 3 and Node.js, then run from the repository root:

```sh
AU_SERVICE_TX=0 AU_EXTENDED_TX=0 AU_POCSAG_RX=1 sh src/build.sh
mkdir -p dist
cp src/wavex-uv32.bin dist/wavex-au-6.10.1-public-example-pocsag.bin
python3 tools/package_au.py dist/wavex-au-6.10.1-public-example-pocsag.bin --studio
```

`AU_EXTENDED_TX` defaults to `AU_SERVICE_TX`; set it to `0` to exclude the MURS/220 experiment. `AU_SERVICE_TX=0` disables service TX. `AU_POCSAG_RX=0` omits the pager decoder. [CI](.github/workflows/build.yml) builds all four service/pager combinations and runs regression checks. `python3 tests/check_build_matrix.py` checks those builds locally.

## Validation and project notes

6.10.0 broadcast audio and paging have user hardware observations; their main chip reports 4829. 6.10.1 builds and passes local regression tests, but the new FM meter has not yet been verified on the radio. Registers and intended behavior are covered by mocked tests; RF performance is not calibrated.

Personal channel plans, service pairs and RIC/alias mappings are omitted from this public branch, including from the bundled firmware and HTML. The supplied channel CSV is a synthetic RX-only example for exercising zones; names such as ZONE2 EX are not actual RFS assignments. Import your own CHIRP CSV through Studio. An existing radio's stored memories may persist; flashing does not guarantee they are cleared.

See [public build notes](PUBLIC-BUILD.md), [Bluetooth protocol](docs/BLUETOOTH.md) and [changelog](CHANGELOG.md). Zone labels reflect the AU interface; the public examples do not constitute a service frequency plan.

## Attribution and licence

Based on [uv32-wavex/wavex-uv32](https://github.com/uv32-wavex/wavex-uv32). Original upstream authorship and Git history are retained. The RF port follows the upstream 8.4c release source attachment; see the provenance in PUBLIC-BUILD.md. Distributed under [GPL-3.0](LICENSE); source for the bundled firmware is included in this branch. Upstream documentation may describe features or policies that differ from this AU build.

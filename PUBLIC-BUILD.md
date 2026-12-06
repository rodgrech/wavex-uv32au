# Public 6.10.1 build

This branch shares the firmware implementation and Studio without the owner's programming data. `src/channels.csv` contains synthetic RX-only examples; `src/pocsag_aliases.h` and the web alias map are empty. `src/au_services.h` has an inert sentinel and no service pairs. Profiles, local labels and private notes are excluded. Tests use synthetic RICs/names, not exported live aliases.

Import a personal CHIRP CSV through Studio to program your own memories. Zone names UHF CB/RFS/Marine map to the CSV Zone field; other entries are classified by frequency/mode. Do not transmit based on example labels. The public bundle disables service and extended TX at compile time. Existing settings/channel memories in the radio may survive a firmware update.

Source changes use the same 6.10.1 implementation as the private development build; the bundled programming data and TX build flags differ. The manifest records the public artifact identity. No personal build binary or historical backup is included.

## Upstream RF provenance

Base implementation: https://github.com/uv32-wavex/wavex-uv32

RF port reference: `wavex-uv32-8.4c-main.c` attached to the upstream v8.4c release (asset 838389930), SHA-256 `73c2820540285db3a1386080b6187d7fc466ff425d54180a16d2dcf3801606f9`. The tag's main.c differs from this attachment. Chip-specific setup, FM address fallback and FM RSSI read helpers were selected; no donor-radio PA or crystal trim values were copied.

User hardware observations confirm 4829 and working FM audio on 6.10.0. 6.10.1's FM meter is locally tested but not yet verified live. The RF path and TX audio remain uncalibrated. The factory update loader remains untouched; no verified original stock image is held here.

## Validation

The public example build passes firmware/alias/zone/RF/POCSAG/microphone/name/settings C and Python regressions, plus the JavaScript importer, satellite, pager, diagnostic, feedback, virtual display, Studio and Bluetooth update tests. Windows Node.js was used for the JavaScript checks; WSL hosted the compiler/Python checks. For a Linux environment with all prerequisites installed, run `python3 tools/check_public.py` after packaging.

# Bluetooth protocol

The UV-32's Bluetooth module is a BLE serial bridge. WaveX talks to it on the processor's serial port; the [Link app](../link.html) talks to it with Web Bluetooth. You can write your own client in anything that speaks BLE.

## BLE side

- Service `FFE0`. Characteristics: `FFE1` (read / write / write-without-response / notify): the serial data; `FF31` (write); `FFE2` (read).
- Subscribe to notifications on `FFE1`, write commands to `FFE1`. Some modules answer on a different characteristic; the Link app listens on every notify characteristic and probes which one accepts writes.
- Writes of up to 20 bytes are safe.

## Serial side (inside the radio)

- Module UART on PB6/PB7, **9600 baud 8N1** on the units seen so far. WaveX tries 9600, 4800, 2400, 19200, 14400, 38400, 57600, 28800, 115200, 230400 in turn until it sees two sensible command lines, then keeps that speed until power-off.
- The module's link pin (PA14) goes high while a phone/PC is connected.

## Commands (text lines, `\n` terminated)

| Send | Reply / effect |
|---|---|
| `?` | `#UV32 fw 6.8 Bluetooth` |
| `S` | one status line (see below) |
| `N<name>` | report the browser-cached device name to the radio display, `OK`; does not rename the BLE module |
| `F<hz>` | tune the VFO to that frequency in Hz, `OK` / `ERR` |
| `T<text>` | send a TEXT message over the air; later `K` (delivered) or `X` (not delivered) |
| `K<code>` | press a key (codes below), `OK` |
| `G<index>` | go to channel (0-based), `OK` |
| `C<start>` | channel list from `start`, 5 per page |
| `U<len>,<crc32 hex>` | start a firmware update (see below) |

The radio also sends on its own:

- `S;…` status about every half second while linked
- `R<text>` a TEXT message that arrived over the air

### Status line

```
S;hz;name;bars;open;tx;bat%;lat,lon;mode;chan;level;sql;scan;dual;screen
```

`mode` is `C` channel, `V` VFO or `F` FM broadcast; `chan` is 1-based; `level` is the raw signal reading; `open`, `tx`, `scan`, `dual` are 0/1; `screen` is which screen is up (0 = home).

### Channel lines

```
c;index;number;hz;name;flags
c;more;next_start        (another page follows)
c;end
```

### Key codes

| Code | Key | Code | Key |
|---|---|---|---|
| 0 | back | 10 | 8 |
| 1 | OK | 11 | 0 |
| 4 | 3 | 12 | 1 |
| 5 | 6 | 13 | 4 |
| 6 | 9 | 14 | 7 |
| 7 | # | 15 | * |
| 8 | 2 | 16 | up |
| 9 | 5 | 17 | down |
| 18 | P2 | 19 | P1 |

## Firmware update

1. Send `U<length>,<crc32 of the whole image, hex>`. Refused unless the speed is settled, the image is 4 KB–120 KB, and the battery is at least 6 bars.
2. The radio replies `OK`, shows the update screen and asks for pages: `N` + 3 hex digits (page number).
3. Answer each request with: `A5 5A`, page number (2 bytes, little-endian), 1024 bytes of image (pad the last page with `FF`), CRC32 of those 1024 bytes (4 bytes, little-endian). CRC32 is the usual zlib/PNG one.
4. A bad frame is simply asked for again.
5. After the last page the radio checks the whole image: `D` = done, it restarts into the new firmware; `E` = mismatch, it starts again from page 0.

Page 0 is erased first and written last, so if the update stops half way the loader sees no valid program and waits for the cable. Pages below `0x08001000` (the loader) are never erased.

## Editable advertised name (AU build)

Settings > Bluetooth > Name > OK opens a 15-character keypad editor.
Use 2-9 for letters (repeat to cycle), 0 for space/0, 1 for -/_/1,
# or P1 to start another character on the same key, * to delete,
BACK to cancel and OK to apply. The radio editor uses uppercase letters;
existing names may also contain lowercase letters and periods.

Turn Bluetooth on, then use Disconnect in the Link page before applying.
The driver refuses connected operation, discovers a name-query dialect,
tries bounded name commands, verifies exact readback, restarts the module,
and verifies again. It restores the cable UART configuration on exit.
Only a successful second readback displays Name verified after restart.
No UUIDs, PINs or pairing/security settings are changed.

The module's exact command dialect is not identified on this unit, so a
physical test is still required. If it reports Module did not answer or
Rename not verified, the requested name must not be assumed applied.
The module stores the successful name; the MCU settings-page format is
unchanged. A computer may retain a cached Bluetooth name until rediscovery.

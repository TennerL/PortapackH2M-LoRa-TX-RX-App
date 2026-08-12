# LoRa Lab for PortaPack H4M

Target: **HackRF One + PortaPack H4M running Mayhem v2.4.0**.

The ready-to-install files are in [`dist/`](dist/):

- `lora_rx.ppma` — EU868 LoRa activity/preamble monitor;
- `lora_tx.ppma` — raw LoRa packet transmitter with a 1% duty-cycle guard.

This is raw LoRa PHY, not LoRaWAN. It does not join networks, store keys, or
decrypt traffic.

## Install on the PortaPack

1. Confirm the device reports Mayhem **v2.4.0** under **Settings > About**.
2. Power the PortaPack off and remove its microSD card, or expose the card with
   Mayhem's **USB SD** app.
3. Open the card and locate the top-level `APPS` folder. Create it if missing.
4. Copy both files from this project's `dist` folder into `APPS`:

   ```text
   APPS/lora_rx.ppma
   APPS/lora_tx.ppma
   ```

5. Safely eject the card and reboot the PortaPack.
6. Open **Receive > LoRa RX** for monitoring or **Transmit > LoRa TX** to send.

No firmware flashing is required. These packages contain both the M0 user
interface and their matching M4 baseband images. They deliberately carry the
official v2.4.0 external-app hash (`0xa6685c6b`) and header ABI 3; another
firmware version will reject them.

## Operation

Both apps default to 868.100 MHz, bandwidth 125 kHz, public sync word `0x12`,
explicit header, payload CRC, and an eight-symbol preamble.

The RX app lets you choose SF7–SF12 and adjust LNA/VGA/AMP gain. It reports
detected LoRa-like preambles and confidence. It is an activity monitor: this
version does **not** decode or display received payload bytes.

The TX app is locked to 868.100 MHz. Choose SF7–SF12 and coding rate 4/5–4/8,
edit a payload of up to 48 bytes, and press Start. It creates standards-style
explicit-header LoRa packets and enforces a conservative one-percent wait
between sends. Attach a suitable 868 MHz antenna before transmitting.

The duty-cycle guard is an aid, not a substitute for checking the frequency,
power, airtime, and licensing rules at your operating location. Transmit only
messages and on systems you are authorized to use.

## Tests and source

The portable LoRa encoder and calculations are under `include/` and `src/`.
The Mayhem v2.4.0 UI/baseband adapters are under `mayhem/`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/lora_lab_cli 42
```

The release packages were cross-compiled against Mayhem tag `v2.4.0` with the
official GCC ARM 9.2.1 Docker toolchain. See [`mayhem/INTEGRATION.md`](mayhem/INTEGRATION.md)
for source integration and reproduction notes.

## License

GPL-2.0-or-later. The PHY encoding implementation includes adaptations from
MyriadRF LoRa-SDR under the Boost Software License 1.0; see source notices.

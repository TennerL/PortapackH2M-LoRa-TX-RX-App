# H2M LoRa v2.4.0 – RX Fix 1

Diese Version behebt die blockierte Bedienung und die dauernden Meldungen
`LoRa preamble SF7 conf 255`.

## Schnellste Aktualisierung

Wenn das vorherige passende H2M-Paket bereits installiert ist, reicht es,
`APPS/lora_rx.ppma` nach `/APPS/lora_rx.ppma` auf der SD-Karte zu kopieren und
die vorhandene Datei zu ersetzen. Danach das PortaPack neu starten.

## Vollstaendige Installation

1. `FIRMWARE/lora-h2m-v2.4.0-rxfix1.ppfw.tar` unveraendert nach `/FIRMWARE`
   auf der SD-Karte kopieren.
2. Am PortaPack `Utilities` -> `Flash Utility` oeffnen.
3. Die TAR-Datei auswaehlen, bestaetigen und waehrend des Flashens nicht
   ausschalten.

Die TAR-Datei installiert Firmware und Apps gemeinsam. RX meldet nun nur die
steigende Flanke einer erkannten Praeambel statt jedes einzelne Symbol.

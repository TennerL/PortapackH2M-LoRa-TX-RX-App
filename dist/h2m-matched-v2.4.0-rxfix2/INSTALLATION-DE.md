# LoRa RX FIX2 – H2M / Mayhem v2.4.0

## Wichtig: alte Kopien zuerst entfernen

1. In der SD-Dateiverwaltung von `hackrf.app` den Ordner `/APPS` oeffnen.
2. Alle alten oder umbenannten LoRa-RX-Kopien entfernen, insbesondere
   `lora_rx.ppma`. Keine zweite RX-PPMA unter anderem Namen behalten.
3. Diese neue Datei `APPS/lora_rx.ppma` exakt als `/APPS/lora_rx.ppma`
   hochladen.
4. Das PortaPack vollstaendig neu starten (nicht nur die App schliessen).
5. Im normalen PortaPack-Menue `Receive` oeffnen. `LoRa RX` steht jetzt an
   Position 0.

Nach dem Start muss oben eindeutig **LoRa RX FIX2** und in der Konsole
**RX FIX2 868.100 / BW125** stehen. Fehlt `FIX2`, wird noch eine alte Datei
gestartet.

FIX2 begrenzt Baseband-Meldungen hart auf maximal zwei pro Sekunde. Dadurch
bleiben Encoder, Richtungstasten und Zurueck-Taste auch bei einem dauerhaft
falsch erkannten Signal bedienbar.

Alternativ kann `FIRMWARE/lora-h2m-v2.4.0-rxfix2.ppfw.tar` ueber
`Utilities` -> `Flash Utility` installiert werden. Dabei werden Firmware und
alle passenden Apps gemeinsam installiert.

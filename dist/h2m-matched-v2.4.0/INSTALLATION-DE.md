# LoRa-Paket fuer PortaPack H2M / Mayhem v2.4.0

Dieses Paket enthaelt Firmware und LoRa-Apps aus **demselben Build**. Die alten
einzeln gelieferten PPMA-Dateien nicht mit dieser Firmware mischen.

## Empfohlene Installation direkt am PortaPack

1. Den Inhalt der SD-Karte vorsichtshalber sichern und das PortaPack ausreichend
   mit Strom versorgen.
2. `FIRMWARE/lora-h2m-matched-v2.4.0.ppfw.tar` unveraendert in den Ordner
   `/FIRMWARE` auf der SD-Karte kopieren. Nicht am Computer entpacken.
3. SD-Karte einsetzen und das PortaPack starten.
4. Im Hauptmenue `Utilities` -> `Flash Utility` oeffnen.
5. `lora-h2m-matched-v2.4.0.ppfw.tar` auswaehlen und die Warnung bestaetigen.
6. Waehrend des Flashens nicht ausschalten. Das Geraet startet danach neu.

Das TAR entpackt automatisch die passenden Apps nach `/APPS` und flasht die
passende Firmware. Die separat beiliegenden Dateien unter `APPS/` dienen nur
als Ersatzkopien.

## Falls die TAR-Datei nicht angezeigt wird

1. `FIRMWARE/portapack-mayhem_v2.4.0-lora.bin` nach `/FIRMWARE` kopieren.
2. Die beiden Dateien aus `APPS/` nach `/APPS` kopieren und vorhandene
   `lora_rx.ppma` und `lora_tx.ppma` ersetzen.
3. In `Utilities` -> `Flash Utility` die BIN-Datei auswaehlen und bestaetigen.

## Hinweise

- Zielhardware: PortaPack H2M mit HackRF One.
- LoRa TX nur auf erlaubten Frequenzen, mit erlaubter Leistung und unter
  Beachtung der regionalen Duty-Cycle-Regeln verwenden.
- RX zeigt LoRa-Aktivitaet/Praeambelerkennung; es ist kein vollstaendiger
  LoRaWAN-Payload-Decoder.
- Falls das Flashen fehlschlaegt, ist eine Wiederherstellung ueber HackRF-DFU
  erforderlich.

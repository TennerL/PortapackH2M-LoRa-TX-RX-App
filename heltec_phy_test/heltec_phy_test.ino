#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

#define LORA_SCK 9
#define LORA_MISO 11
#define LORA_MOSI 10
#define LORA_CS 8
#define LORA_RST 12
#define LORA_BUSY 13
#define LORA_DIO1 14

SPIClass LoRaSPI(FSPI);
SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RST, LORA_BUSY, LoRaSPI);
uint16_t sequence = 0;

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("Heltec V3 LoRa PHY receiver test");
  LoRaSPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);

  // Fixed EU868 test channel. 0x34 is LoRaWAN's public sync word. CR 4/8
  // is intentionally used for the current robust PortaPack PHY test; real
  // EU868 LoRaWAN DR5 normally uses CR 4/5. The final 1.8 is the Heltec V3
  // TCXO voltage.
  int16_t state = radio.begin(868.1, 125.0, 7, 8, 0x34, 10, 8, 1.8);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("SX1262 init failed: %d\n", state);
    while (true) delay(1000);
  }
  radio.explicitHeader();
  radio.setCRC(true);
  Serial.println("TX ready: 868.1 MHz SF7 BW125 CR4/8 sync 0x34");
}

void loop() {
  // Printable fixed-length diagnostic payload. This deliberately isolates
  // payload symbol/whitening errors from LoRaWAN frame parsing.
  char frame[24];
  snprintf(frame, sizeof(frame), "LWTEST-%04u-ABCDEFGHIJK", sequence);

  Serial.printf("TX test frame #%u ... ", sequence++);
  int16_t state = radio.transmit(reinterpret_cast<uint8_t*>(frame), 23);
  Serial.println(state == RADIOLIB_ERR_NONE ? "OK" : String("error ") + state);
  delay(5000);
}

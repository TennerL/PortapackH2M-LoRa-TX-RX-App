#include "ui.hpp"
#include "ui_lora_tx.hpp"
#include "ui_navigation.hpp"
#include "external_app.hpp"

namespace ui::external_app::lora_tx {
void initialize_app(NavigationView& nav) { nav.push<LoRaTxView>(); }
}

extern "C" {
__attribute__((section(".external_app.app_lora_tx.application_information"), used))
application_information_t _application_information_lora_tx = {
    (uint8_t*)0x00000000, ui::external_app::lora_tx::initialize_app,
    // Official Mayhem v2.4.0 external-app compatibility hash.
    CURRENT_HEADER_VERSION, 0xa6685c6b, "LoRa TX",
    {0x00,0x00,0x01,0x80,0x03,0xC0,0x07,0xE0,0x0E,0x70,0x1C,0x38,0x38,0x1C,0x70,0x0E,
     0xE0,0x07,0xC0,0x03,0x80,0x01,0xC0,0x03,0xE0,0x07,0x70,0x0E,0x38,0x1C,0x00,0x00},
    ui::Color::orange().v, app_location_t::TX, -1, {'L','R','T','X'}, 0x00000000};
}

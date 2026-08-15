#include "ui.hpp"
#include "ui_lora_rx.hpp"
#include "ui_navigation.hpp"
#include "external_app.hpp"

namespace ui::external_app::lora_rx {
void initialize_app(NavigationView& nav) { nav.push<LoRaRxView>(); }
}

extern "C" {
__attribute__((section(".external_app.app_lora_rx.application_information"), used))
application_information_t _application_information_lora_rx = {
    (uint8_t*)0x00000000, ui::external_app::lora_rx::initialize_app,
    // Official Mayhem v2.4.0 external-app compatibility hash.
    CURRENT_HEADER_VERSION, 0xa6685c6b, "LoRaWAN RX",
    {0x00,0x00,0x80,0x01,0xC0,0x03,0xE0,0x07,0x70,0x0E,0x38,0x1C,0x1C,0x38,0x0E,0x70,
     0x07,0xE0,0x03,0xC0,0x01,0x80,0x03,0xC0,0x07,0xE0,0x0E,0x70,0x1C,0x38,0x00,0x00},
    ui::Color::cyan().v, app_location_t::RX, -1, {'L','R','R','X'}, 0x00000000};
}

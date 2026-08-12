#pragma once

#include "lora_app_shared.hpp"
#include "lora_core.hpp"
#include "radio_state.hpp"
#include "ui.hpp"
#include "ui_navigation.hpp"
#include "ui_transmitter.hpp"

namespace ui::external_app::lora_tx {

class LoRaTxView : public View {
   public:
    explicit LoRaTxView(NavigationView& nav);
    ~LoRaTxView();
    void focus() override;
    std::string title() const override { return "LoRa TX"; }

   private:
    void start();
    void stop();
    void edit_payload();
    void on_event(const lora_app::EventMessage& event);
    NavigationView& nav_;
    TxRadioState radio_state_{};
    std::string payload_{"PORTAPACK"};
    uint8_t sf_{7};
    uint8_t cr_{1};
    uint64_t next_allowed_ms_{0};
    Labels labels_{{
        {{0,0}, "EU868: 868.100 MHz / BW125", Color::light_grey()},
        {{0,32}, "SF:       CR:", Color::light_grey()},
        {{0,64}, "Payload:", Color::light_grey()},
    }};
    OptionsField sf_field_{{24,32}, 5, {{"SF7",7},{"SF8",8},{"SF9",9},{"SF10",10},{"SF11",11},{"SF12",12}}};
    OptionsField cr_field_{{120,32}, 4, {{"4/5",1},{"4/6",2},{"4/7",3},{"4/8",4}}};
    Button payload_button_{{0,80,128,32}, "Set payload"};
    Text payload_text_{{0,112,240,16}, "PORTAPACK"};
    Text status_{{0,136,240,32}, "Ready - 1% guard"};
    TransmitterView transmitter_{176, 10000, 0};
    MessageHandlerRegistration handler_{Message::ID::TestAppPacket,
        [this](const Message* p) { on_event(*reinterpret_cast<const lora_app::EventMessage*>(p)); }};
};

}  // namespace ui::external_app::lora_tx

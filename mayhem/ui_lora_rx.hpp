#pragma once

#include "lora_app_shared.hpp"
#include "radio_state.hpp"
#include "ui.hpp"
#include "ui_freq_field.hpp"
#include "ui_navigation.hpp"
#include "ui_receiver.hpp"

namespace ui::external_app::lora_rx {

class LoRaRxView : public View {
   public:
    explicit LoRaRxView(NavigationView& nav);
    ~LoRaRxView();
    void focus() override;
    std::string title() const override { return "LoRa RX FIX5"; }

   private:
    void configure();
    void on_event(const lora_app::EventMessage& event);
    NavigationView& nav_;
    RxRadioState radio_state_{};
    uint8_t sf_{7};
    uint32_t detections_{0};
    bool preamble_log_enabled_{false};
    Labels labels_{{
        {{0, 16}, "EU868 BW125", Color::light_grey()},
        {{0, 64}, "LoRa activity:", Color::light_grey()},
        {{0, 96}, "Preamble confidence:", Color::light_grey()},
    }};
    RxFrequencyField frequency_{{0, 0}, nav_};
    OptionsField sf_field_{{0, 32}, 5, {{"SF7",7},{"SF8",8},{"SF9",9},{"SF10",10},{"SF11",11},{"SF12",12}}};
    LNAGainField lna_{{96, 32}};
    VGAGainField vga_{{144, 32}};
    RFAmpField amp_{{192, 32}};
    Text activity_{{0, 80, 240, 16}, "Waiting"};
    ProgressBar confidence_{{0, 112, 240, 16}};
    Text telemetry_{{0, 128, 240, 16}, "Level: waiting"};
    Checkbox preamble_log_{{0, 144}, 15, "Preamble log", false};
    Console console_{{0, 176, 240, 128}};
    MessageHandlerRegistration handler_{Message::ID::TestAppPacket,
        [this](const Message* p) { on_event(*reinterpret_cast<const lora_app::EventMessage*>(p)); }};
};

}  // namespace ui::external_app::lora_rx

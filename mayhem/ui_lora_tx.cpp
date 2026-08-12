#include "ui_lora_tx.hpp"

#include "baseband_api.hpp"
#include "ch.h"
#include "core_control.hpp"
#include "oversample.hpp"
#include "portapack_shared_memory.hpp"
#include "string_format.hpp"
#include "transmitter_model.hpp"
#include "ui_spectrum.hpp"
#include "ui_textentry.hpp"

#include <algorithm>
#include <cstring>

using namespace portapack;

namespace {
bool send_config(const lora_app::ConfigMessage& message) {
    shared_memory.baseband_message = &message;
    creg::m0apptxevent::assert_event();
    for (size_t wait = 0; shared_memory.baseband_message && wait < 500; ++wait)
        chThdSleepMilliseconds(1);
    if (shared_memory.baseband_message) {
        shared_memory.baseband_message = nullptr;
        return false;
    }
    return true;
}
}

namespace ui::external_app::lora_tx {

LoRaTxView::LoRaTxView(NavigationView& nav) : nav_{nav} {
    add_children({&labels_, &sf_field_, &cr_field_, &payload_button_, &payload_text_,
                  &status_, &transmitter_});
    transmitter_model.set_target_frequency(868100000);
    sf_field_.set_by_value(sf_);
    cr_field_.set_by_value(cr_);
    sf_field_.on_change = [this](size_t, OptionsField::value_t v) { sf_ = v; };
    cr_field_.on_change = [this](size_t, OptionsField::value_t v) { cr_ = v; };
    payload_button_.on_select = [this](Button&) { edit_payload(); };
    transmitter_.on_edit_frequency = [this]() {
        nav_.display_modal("EU868 preset", "This build is locked to\n868.100 MHz for safety.");
    };
    transmitter_.on_start = [this]() { start(); };
    transmitter_.on_stop = [this]() { stop(); };
}

void LoRaTxView::edit_payload() {
    text_prompt(nav_, payload_, 48, ENTER_KEYBOARD_MODE_ALPHA,
        [this](std::string& value) { payload_ = value; payload_text_.set(payload_); });
}

void LoRaTxView::start() {
    if (payload_.empty()) { nav_.display_modal("LoRa TX", "Payload is empty."); return; }
    const uint64_t now = chTimeNow();
    if (now < next_allowed_ms_) {
        nav_.display_modal("Duty-cycle guard", "Please wait " +
            to_string_dec_uint(static_cast<uint32_t>((next_allowed_ms_ - now + 999) / 1000)) + " seconds.");
        return;
    }
    lora::Config config;
    config.frequency_hz = 868100000;
    config.spreading_factor = sf_;
    config.coding_rate = cr_;
    const auto symbols = lora::encode_payload(config,
        reinterpret_cast<const uint8_t*>(payload_.data()), payload_.size());
    if (symbols.empty() || symbols.size() > lora_app::max_symbols) {
        nav_.display_modal("LoRa TX", "Encoded packet is too large."); return;
    }
    std::memcpy(shared_memory.bb_data.data, symbols.data(), symbols.size() * sizeof(uint16_t));
    baseband::run_prepared_image(portapack::memory::map::m4_code.base());
    baseband::set_sample_rate(lora_app::sample_rate, get_oversample_rate(lora_app::sample_rate));
    transmitter_model.set_sampling_rate(get_actual_sample_rate(lora_app::sample_rate));
    transmitter_model.set_baseband_bandwidth(filter_bandwidth_for_sampling_rate(lora_app::sample_rate));
    transmitter_model.enable();
    const lora_app::ConfigMessage message{lora_app::Command::ConfigureTx, sf_, cr_, 0x12,
                                          static_cast<uint16_t>(symbols.size())};
    if (!send_config(message)) {
        transmitter_model.disable();
        baseband::shutdown();
        status_.set("BASEBAND TIMEOUT");
        return;
    }
    transmitter_.set_transmitting(true);
    const uint32_t airtime = lora::packet_airtime_us(config, payload_.size());
    next_allowed_ms_ = now + (static_cast<uint64_t>(airtime) + 999) / 1000 * 100;
    status_.set("TX " + to_string_dec_uint(airtime / 1000) + " ms");
}

void LoRaTxView::on_event(const lora_app::EventMessage& event) {
    if (event.type == lora_app::EventMessage::Type::TxDone) stop();
}

void LoRaTxView::stop() {
    transmitter_.set_transmitting(false);
    transmitter_model.disable();
    baseband::shutdown();
    status_.set("Ready - 1% guard");
}

void LoRaTxView::focus() { sf_field_.focus(); }
LoRaTxView::~LoRaTxView() { stop(); }

}  // namespace ui::external_app::lora_tx

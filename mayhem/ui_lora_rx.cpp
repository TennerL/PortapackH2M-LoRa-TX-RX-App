#include "ui_lora_rx.hpp"
#include "baseband_api.hpp"
#include "ch.h"
#include "core_control.hpp"
#include "oversample.hpp"
#include "portapack_shared_memory.hpp"
#include "receiver_model.hpp"
#include "string_format.hpp"
#include "ui_spectrum.hpp"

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

namespace ui::external_app::lora_rx {

LoRaRxView::LoRaRxView(NavigationView& nav) : nav_{nav} {
    add_children({&labels_, &frequency_, &sf_field_, &lna_, &vga_, &amp_,
                  &activity_, &confidence_, &telemetry_, &preamble_log_, &console_});
    preamble_log_.on_select = [this](Checkbox&, bool value) {
        preamble_log_enabled_ = value;
    };
    receiver_model.set_target_frequency(868100000);
    frequency_.set_value(868100000);
    frequency_.set_step(100000);
    sf_field_.set_by_value(sf_);
    sf_field_.on_change = [this](size_t, OptionsField::value_t value) {
        sf_ = static_cast<uint8_t>(value);
        configure();
    };
    baseband::run_prepared_image(portapack::memory::map::m4_code.base());
    baseband::set_sample_rate(lora_app::sample_rate, get_oversample_rate(lora_app::sample_rate));
    receiver_model.set_sampling_rate(get_actual_sample_rate(lora_app::sample_rate));
    receiver_model.set_baseband_bandwidth(filter_bandwidth_for_sampling_rate(lora_app::sample_rate));
    receiver_model.set_modulation(ReceiverModel::Mode::Capture);
    receiver_model.enable();
    // 32/32 dB clips a nearby +10 dBm LoRa transmitter (measured peaks near
    // 0 dBFS). Conservative defaults preserve chirp shape; both values remain
    // adjustable from the on-screen gain fields for weak remote transmitters.
    receiver_model.set_lna(32);
    receiver_model.set_vga(16);
    lna_.set_value(32);
    vga_.set_value(16);
    configure();
    console_.writeln("LoRaWAN RAW TEST");
}

void LoRaRxView::configure() {
    const lora_app::ConfigMessage message{
        lora_app::Command::ConfigureRx, sf_, 1, 0x34};
    if (send_config(message))
        activity_.set("Listening SF" + to_string_dec_uint(sf_));
    else
        activity_.set("BASEBAND TIMEOUT");
}

void LoRaRxView::on_event(const lora_app::EventMessage& event) {
    if (event.type == lora_app::EventMessage::Type::Symbol) {
        // Ignore noise-only telemetry between frames. Keep the last real LoRa
        // packet/preamble level visible instead of immediately replacing it
        // with the receiver noise floor.
        if (event.confidence < 30) return;
        confidence_.set_value(event.confidence * 100 / 255);
        uint32_t scaled_power = std::max<uint32_t>(1, event.value);
        int dbfs = 0;
        while (scaled_power < 16129) { scaled_power <<= 1; dbfs -= 3; }
        telemetry_.set("Level " + to_string_dec_int(dbfs) + " dBFS  Q " +
                       to_string_dec_uint(event.confidence * 100 / 255) + "%");
        return;
    }
    if (event.type == lora_app::EventMessage::Type::Packet) {
        ++detections_;
        activity_.set("Packet " + to_string_dec_uint(event.value) + " B");
        const auto length = std::min<size_t>(event.value, sizeof(shared_memory.bb_data.data));
        std::string text;
        for (size_t i = 0; i < length; ++i) {
            const char c = static_cast<char>(shared_memory.bb_data.data[i]);
            text.push_back(c >= 32 && c <= 126 ? c : '.');
        }
        console_.writeln(text);
        return;
    }
    if (event.type == lora_app::EventMessage::Type::FrameStage) {
        activity_.set("Header " + to_string_dec_uint(event.value) + " B CR4/" +
                      to_string_dec_uint(event.confidence + 4));
        return;
    }
    if (event.type == lora_app::EventMessage::Type::Diagnostic) {
        const uint8_t stage = event.value >> 8;
        const int8_t value = static_cast<int8_t>(event.value & 0xff);
        const std::string name = "Stage " + to_string_dec_uint(stage);
        activity_.set(name + " fail " + to_string_dec_int(value));
        console_.writeln(name + " fail bin " + to_string_dec_int(value) +
                         " conf " + to_string_dec_uint(event.confidence));
        return;
    }
    if (event.type == lora_app::EventMessage::Type::CrcError) {
        activity_.set("CRC error");
        std::string text{"[CRC!] "};
        const auto length = std::min<size_t>(event.value, sizeof(shared_memory.bb_data.data));
        for (size_t i = 0; i < length; ++i) {
            const char c = static_cast<char>(shared_memory.bb_data.data[i]);
            text.push_back(c >= 32 && c <= 126 ? c : '.');
        }
        console_.writeln(text);
        return;
    }
    if (event.type != lora_app::EventMessage::Type::Activity) return;
    ++detections_;
    confidence_.set_value(event.confidence * 100 / 255);
    activity_.set("Detected " + to_string_dec_uint(detections_));
    if (preamble_log_enabled_)
        console_.writeln("LoRa preamble SF" + to_string_dec_uint(sf_) +
                         " conf " + to_string_dec_uint(event.confidence));
}

void LoRaRxView::focus() { frequency_.focus(); }

LoRaRxView::~LoRaRxView() {
    receiver_model.disable();
    baseband::shutdown();
}

}  // namespace ui::external_app::lora_rx

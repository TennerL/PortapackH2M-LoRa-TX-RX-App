#include "proc_lora_tx.hpp"

#include "event_m4.hpp"
#include "portapack_shared_memory.hpp"
#include "sine_table_int8.hpp"

#include <algorithm>
#include <memory>

void LoRaTxProcessor::begin_symbol(uint16_t symbol, bool down, bool quarter) {
    const uint32_t chips = uint32_t{1} << sf_;
    symbol &= chips - 1;
    symbol_samples_ = chips * lora_app::oversample * lora_app::hardware_oversample;
    samples_left_ = quarter ? symbol_samples_ / 4 : symbol_samples_;
    down_ = down;
    phase_ = 0;
    // f0 = -BW/2 + symbol*BW/N, represented as phase turns/sample.
    phase_delta_ = -(int64_t{1} << 31) * lora_app::bandwidth / lora_app::hardware_sample_rate;
    phase_delta_ += (int64_t{1} << 32) * lora_app::bandwidth * symbol /
                    (static_cast<int64_t>(chips) * lora_app::hardware_sample_rate);
    phase_delta_step_ = (int64_t{1} << 32) * lora_app::bandwidth /
                        (static_cast<int64_t>(symbol_samples_) * lora_app::hardware_sample_rate);
    if (down_) {
        phase_delta_ = -phase_delta_;
        phase_delta_step_ = -phase_delta_step_;
    }
}

void LoRaTxProcessor::advance_state() {
    const auto* symbols = reinterpret_cast<const uint16_t*>(shared_memory.bb_data.data);
    switch (state_) {
        case State::Preamble:
            if (--preamble_left_) begin_symbol(0);
            else { state_ = State::Sync0; begin_symbol(static_cast<uint16_t>((sync_ >> 4) * 8)); }
            break;
        case State::Sync0:
            state_ = State::Sync1; begin_symbol(static_cast<uint16_t>((sync_ & 0x0f) * 8)); break;
        case State::Sync1: state_ = State::Down0; begin_symbol(0, true); break;
        case State::Down0: state_ = State::Down1; begin_symbol(0, true); break;
        case State::Down1: state_ = State::Quarter; begin_symbol(0, true, true); break;
        case State::Quarter:
            state_ = State::Data; data_index_ = 0; begin_symbol(symbols[data_index_++]); break;
        case State::Data:
            if (data_index_ < symbol_count_) begin_symbol(symbols[data_index_++]);
            else {
                state_ = State::Idle;
                event_.type = lora_app::EventMessage::Type::TxDone;
                event_.value = 0;
                event_.confidence = 0;
                shared_memory.application_queue.push(event_);
            }
            break;
        default: break;
    }
}

void LoRaTxProcessor::execute(const buffer_c8_t& buffer) {
    for (size_t n = 0; n < buffer.count; ++n) {
        if (state_ == State::Idle) { buffer.p[n] = {0, 0}; continue; }
        const uint8_t index = static_cast<uint8_t>(phase_ >> 24);
        buffer.p[n] = {sine_table_i8[static_cast<uint8_t>(index + 64)], sine_table_i8[index]};
        phase_ += static_cast<uint32_t>(phase_delta_);
        phase_delta_ += phase_delta_step_;
        // A LoRa chirp wraps at the band edge.  Without this mid-symbol
        // wrap, every non-zero data symbol has the wrong instantaneous
        // frequency after it reaches +BW/2 (or -BW/2 for a down-chirp).
        const int64_t half_band = (int64_t{1} << 31) * lora_app::bandwidth /
                                  lora_app::hardware_sample_rate;
        const int64_t full_band = half_band * 2;
        if (!down_ && phase_delta_ >= half_band) phase_delta_ -= full_band;
        if (down_ && phase_delta_ <= -half_band) phase_delta_ += full_band;
        if (--samples_left_ == 0) advance_state();
    }
}

void LoRaTxProcessor::on_message(const Message* const message) {
    if (message->id != Message::ID::TestAppPacket) return;
    const auto& config = *reinterpret_cast<const lora_app::ConfigMessage*>(message);
    if (config.command != lora_app::Command::ConfigureTx || config.sf < 7 || config.sf > 12 ||
        config.symbol_count == 0 || config.symbol_count > lora_app::max_symbols) return;
    sf_ = config.sf;
    sync_ = config.sync;
    symbol_count_ = config.symbol_count;
    preamble_left_ = 8;
    state_ = State::Preamble;
    begin_symbol(0);
}

int main() {
    EventDispatcher dispatcher{std::make_unique<LoRaTxProcessor>()};
    dispatcher.run();
    return 0;
}

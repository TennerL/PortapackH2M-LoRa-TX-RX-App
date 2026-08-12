#pragma once

#include "baseband_processor.hpp"
#include "baseband_thread.hpp"
#include "lora_app_shared.hpp"

class LoRaTxProcessor : public BasebandProcessor {
   public:
    void execute(const buffer_c8_t& buffer) override;
    void on_message(const Message* const message) override;

   private:
    enum class State : uint8_t { Idle, Preamble, Sync0, Sync1, Down0, Down1, Quarter, Data };
    void begin_symbol(uint16_t symbol, bool down = false, bool quarter = false);
    void advance_state();

    State state_{State::Idle};
    uint8_t sf_{7};
    uint8_t sync_{0x12};
    uint16_t symbol_count_{0};
    uint16_t data_index_{0};
    uint8_t preamble_left_{0};
    uint32_t symbol_samples_{0};
    uint32_t samples_left_{0};
    uint32_t phase_{0};
    int64_t phase_delta_{0};
    int64_t phase_delta_step_{0};
    bool down_{false};
    lora_app::EventMessage event_{};
    BasebandThread baseband_thread_{lora_app::hardware_sample_rate, this, baseband::Direction::Transmit};
};

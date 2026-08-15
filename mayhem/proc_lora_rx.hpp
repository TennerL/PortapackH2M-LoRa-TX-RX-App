#pragma once

#include "baseband_processor.hpp"
#include "baseband_thread.hpp"
#include "lora_app_shared.hpp"

#include <array>
#include <complex>

class LoRaRxProcessor : public BasebandProcessor {
   public:
    void execute(const buffer_c8_t& buffer) override;
    void on_message(const Message* const message) override;

   private:
    void finish_symbol();
    void reset_window();
    void reset_receiver();
    bool decode_header();
    void decode_packet();
    void diagnostic(uint8_t stage, int value, uint8_t confidence);
    enum class State : uint8_t { Search, Sync0, Sync1, Down0, Down1, Quarter, Data };
    uint8_t sf_{7};
    uint8_t sync_word_{0x12};
    uint32_t symbol_samples_{1024};
    uint32_t sample_index_{0};
    uint8_t raw_decimation_phase_{0};
    int64_t phase_{0};
    int64_t phase_delta_{0};
    int64_t phase_delta_step_{0};
    std::array<complex16_t, 128> dechirped_128_{};
    std::array<complex16_t, 128> dechirped_inv_128_{};
    std::array<std::complex<float>, 128> spectrum_128_{};
    std::array<complex16_t, 256> dechirped_256_{};
    std::array<complex16_t, 256> dechirped_inv_256_{};
    std::array<std::complex<float>, 256> spectrum_256_{};
    uint16_t fft_size_{128};
    uint16_t fft_index_{0};
    uint16_t fft_stride_{8};
    uint64_t dechirped_power_{0};
    uint64_t raw_power_{0};
    uint32_t raw_power_samples_{0};
    uint8_t max_confidence_{0};
    uint16_t telemetry_symbols_{0};
    uint8_t preamble_run_{0};
    bool preamble_reported_{false};
    uint16_t report_cooldown_{0};
    State state_{State::Search};
    uint16_t preamble_bin_{0};
    uint16_t last_bin_{0};
    bool up_is_normal_{true};
    bool aligned_reference_pending_{false};
    int8_t symbol_sign_{1};
    int8_t data_bin_correction_{0};
    uint32_t skip_samples_{0};
    uint32_t window_samples_{1024};
    std::array<uint16_t, lora_app::max_symbols> symbols_{};
    uint16_t symbol_count_{0};
    uint16_t expected_symbols_{0};
    uint8_t payload_size_{0};
    uint8_t coding_rate_{0};
    bool has_crc_{false};
    bool configured_{false};
    lora_app::EventMessage event_{};
    BasebandThread baseband_thread_{lora_app::hardware_sample_rate, this, baseband::Direction::Receive};
};

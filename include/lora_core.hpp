#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lora {

enum class Bandwidth : uint32_t {
    k62_5kHz = 62500,
    k125kHz = 125000,
    k250kHz = 250000,
    k500kHz = 500000,
};

struct Config {
    uint64_t frequency_hz{868100000};
    Bandwidth bandwidth{Bandwidth::k125kHz};
    uint8_t spreading_factor{7};
    uint8_t coding_rate{1};  // LoRa CR value: 1..4 means 4/5..4/8.
    uint8_t sync_word{0x12};
    uint16_t preamble_symbols{8};
    bool explicit_header{true};
    bool crc{true};
    bool low_data_rate_optimize{false};
};

struct ValidationResult {
    bool valid;
    const char* error;
};

struct Complex8 {
    int8_t i;
    int8_t q;
};

struct Detection {
    bool detected{false};
    uint16_t symbol{0};
    float confidence{0.0f};
};

struct DecodeResult {
    bool valid{false};
    bool crc_ok{false};
    std::vector<uint8_t> payload{};
};

struct Eu868Channel {
    const char* name;
    uint64_t frequency_hz;
    Bandwidth bandwidth;
    uint16_t duty_cycle_permyriad;  // 100 = 1.00%
};

class DutyCycleGuard {
   public:
    explicit DutyCycleGuard(uint16_t duty_cycle_permyriad = 100);
    bool can_transmit(uint64_t now_ms, uint32_t airtime_us) const;
    void record_transmit(uint64_t now_ms, uint32_t airtime_us);
    uint64_t next_allowed_ms() const { return next_allowed_ms_; }

   private:
    uint16_t duty_cycle_permyriad_;
    uint64_t next_allowed_ms_{0};
};

const std::vector<Eu868Channel>& eu868_channels();

ValidationResult validate(const Config& config);
uint32_t symbol_duration_us(const Config& config);
uint32_t packet_airtime_us(const Config& config, std::size_t payload_bytes);
uint16_t payload_crc(const uint8_t* data, std::size_t size);

// Encodes an explicit-header LoRa PHY payload into modulation symbol values.
// The preamble, sync word and SFD are added by the radio/baseband modulator.
std::vector<uint16_t> encode_payload(const Config& config, const uint8_t* data, std::size_t size);
DecodeResult decode_payload_symbols(const Config& config, const uint16_t* symbols, std::size_t count);

// One complex sample per LoRa chip. symbol must be in [0, 2^SF).
std::vector<Complex8> make_symbol(const Config& config, uint16_t symbol, bool upchirp = true);

// Detects a single ideal/near-ideal symbol by dechirping and calculating a DFT.
// This intentionally has no heap-free DSP policy; the PortaPack adapter replaces
// it with the M4 fixed-point FFT while retaining the same symbol convention.
Detection detect_symbol(const Config& config, const Complex8* samples, std::size_t count);

std::string describe(const Config& config);

}  // namespace lora

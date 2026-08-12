#include "lora_core.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    lora::Config config;
    assert(lora::validate(config).valid);
    assert(lora::symbol_duration_us(config) == 1024);
    assert(lora::packet_airtime_us(config, 13) == 46336);

    auto invalid = config;
    invalid.spreading_factor = 6;
    assert(!lora::validate(invalid).valid);

    const uint8_t check[] = {'1','2','3','4','5','6','7','8','9'};
    assert(lora::payload_crc(check, sizeof(check)) == 0x31C3);

    const uint8_t payload[] = {'H', 'E', 'L', 'L', 'O'};
    const auto symbols = lora::encode_payload(config, payload, sizeof(payload));
    assert(symbols.size() == 18);
    const uint16_t expected[] = {101, 25, 29, 17, 85, 49, 37, 13, 92,
                                 108, 35, 32, 90, 57, 22, 1, 28, 82};
    assert(std::equal(symbols.begin(), symbols.end(), std::begin(expected)));
    const auto decoded = lora::decode_payload_symbols(config, symbols.data(), symbols.size());
    assert(decoded.valid && decoded.crc_ok);
    assert(decoded.payload == std::vector<uint8_t>(payload, payload + sizeof(payload)));

    const std::string heltec_text = "HELLO FROM HELTEC V3 #123";
    auto heltec_config = config;
    heltec_config.coding_rate = 4;
    const auto heltec_symbols = lora::encode_payload(
        heltec_config, reinterpret_cast<const uint8_t*>(heltec_text.data()), heltec_text.size());
    const auto heltec_decoded = lora::decode_payload_symbols(
        heltec_config, heltec_symbols.data(), heltec_symbols.size());
    assert(heltec_decoded.valid);
    assert(std::string(heltec_decoded.payload.begin(), heltec_decoded.payload.end()) == heltec_text);

    const auto& channels = lora::eu868_channels();
    assert(channels.size() == 3);
    assert(channels.front().frequency_hz == 868100000);
    lora::DutyCycleGuard guard{100};
    assert(guard.can_transmit(1000, 46336));
    guard.record_transmit(1000, 46336);
    assert(guard.next_allowed_ms() == 5700);
    assert(!guard.can_transmit(5699, 46336));
    assert(guard.can_transmit(5700, 46336));

    for (uint16_t symbol : {uint16_t{0}, uint16_t{1}, uint16_t{42}, uint16_t{127}}) {
        const auto iq = lora::make_symbol(config, symbol);
        assert(iq.size() == 128);
        const auto detected = lora::detect_symbol(config, iq.data(), iq.size());
        assert(detected.detected);
        assert(detected.symbol == symbol);
        assert(detected.confidence > 0.9f);
    }

    std::cout << "all LoRa core tests passed\n";
}

#include "lora_core.hpp"

#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
    lora::Config config;
    const uint16_t wanted = argc > 1 ? static_cast<uint16_t>(std::strtoul(argv[1], nullptr, 0)) : 42;
    const auto iq = lora::make_symbol(config, wanted);
    const auto detection = lora::detect_symbol(config, iq.data(), iq.size());
    std::cout << "LoRa Lab: " << lora::describe(config) << '\n'
              << "symbol time: " << lora::symbol_duration_us(config) << " us\n"
              << "13-byte airtime: " << lora::packet_airtime_us(config, 13) << " us\n"
              << "loopback symbol: " << detection.symbol
              << " confidence: " << detection.confidence << '\n';
    return detection.detected && detection.symbol == wanted ? 0 : 1;
}

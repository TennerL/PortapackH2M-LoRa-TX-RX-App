#pragma once

#include "message.hpp"

#include <cstdint>

namespace lora_app {

static constexpr uint32_t sample_rate = 1000000;
// Mayhem v2.4.0 runs the MAX5864/SGPIO stream at x8 for a requested 1 MHz
// logical rate. Custom processors see those raw samples and must account for
// that hardware rate themselves (there is no automatic decimator here).
static constexpr uint8_t hardware_oversample = 8;
static constexpr uint32_t hardware_sample_rate = sample_rate * hardware_oversample;
static constexpr uint32_t bandwidth = 125000;
static constexpr uint8_t oversample = sample_rate / bandwidth;
static constexpr uint16_t max_symbols = 240;

enum class Command : uint8_t { ConfigureRx, ConfigureTx };

struct ConfigMessage : public Message {
    ConfigMessage(Command command, uint8_t sf, uint8_t cr, uint8_t sync,
                  uint16_t symbol_count = 0)
        : Message{Message::ID::TestAppPacket}, command{command}, sf{sf}, cr{cr},
          sync{sync}, symbol_count{symbol_count} {}
    Command command;
    uint8_t sf;
    uint8_t cr;
    uint8_t sync;
    uint16_t symbol_count;
};

struct EventMessage : public Message {
    enum class Type : uint8_t { Activity, Symbol, FrameStage, Diagnostic, Packet, CrcError, TxDone };
    EventMessage(Type type = Type::Activity, uint16_t value = 0, uint8_t confidence = 0)
        : Message{Message::ID::TestAppPacket}, type{type}, value{value}, confidence{confidence} {}
    Type type;
    uint16_t value;
    uint8_t confidence;
};

}  // namespace lora_app

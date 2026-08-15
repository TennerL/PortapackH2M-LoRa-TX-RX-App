#pragma once

#include <cstddef>
#include <cstdint>

namespace lorawan {

enum class Kind : uint8_t {
    Invalid, JoinRequest, JoinAccept, UnconfirmedUp, UnconfirmedDown,
    ConfirmedUp, ConfirmedDown, RejoinRequest, Proprietary
};

struct Frame {
    bool valid{false};
    Kind kind{Kind::Invalid};
    uint8_t major{0};
    uint32_t dev_addr{0};
    uint16_t frame_counter{0};
    uint8_t fctrl{0};
    uint8_t fopts_length{0};
    bool has_port{false};
    uint8_t port{0};
    size_t payload_offset{0};
    size_t payload_length{0};
    uint32_t mic{0};
    uint64_t join_eui{0};
    uint64_t dev_eui{0};
    uint16_t dev_nonce{0};
};

__attribute__((always_inline)) inline uint16_t le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}
__attribute__((always_inline)) inline uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
__attribute__((always_inline)) inline uint64_t le64(const uint8_t* p) {
    uint64_t v = 0;
    for (size_t i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
    return v;
}

__attribute__((always_inline)) inline Frame parse(const uint8_t* data, size_t length) {
    Frame f{};
    if (!data || length < 5) return f;
    f.major = data[0] & 0x03;
    if (f.major != 0) return f;
    const uint8_t mtype = data[0] >> 5;
    f.kind = static_cast<Kind>(mtype + 1);
    f.mic = le32(data + length - 4);

    if (mtype == 0) {
        if (length != 23) return Frame{};
        f.join_eui = le64(data + 1);
        f.dev_eui = le64(data + 9);
        f.dev_nonce = le16(data + 17);
        f.valid = true;
        return f;
    }
    if (mtype == 1 || mtype == 6 || mtype == 7) {
        f.valid = length >= 12;
        return f;
    }
    if (length < 12) return Frame{};
    f.dev_addr = le32(data + 1);
    f.fctrl = data[5];
    f.fopts_length = f.fctrl & 0x0f;
    const size_t fhdr_end = 8 + f.fopts_length;
    if (fhdr_end > length - 4) return Frame{};
    f.frame_counter = le16(data + 6);
    if (fhdr_end < length - 4) {
        f.has_port = true;
        f.port = data[fhdr_end];
        f.payload_offset = fhdr_end + 1;
        f.payload_length = length - 4 - f.payload_offset;
    }
    f.valid = true;
    return f;
}

__attribute__((always_inline)) inline const char* kind_name(Kind kind) {
    switch (kind) {
        case Kind::JoinRequest: return "JOIN REQ";
        case Kind::JoinAccept: return "JOIN ACCEPT";
        case Kind::UnconfirmedUp: return "UNCONF UP";
        case Kind::UnconfirmedDown: return "UNCONF DOWN";
        case Kind::ConfirmedUp: return "CONF UP";
        case Kind::ConfirmedDown: return "CONF DOWN";
        case Kind::RejoinRequest: return "REJOIN";
        case Kind::Proprietary: return "PROPRIETARY";
        default: return "INVALID";
    }
}

}  // namespace lorawan

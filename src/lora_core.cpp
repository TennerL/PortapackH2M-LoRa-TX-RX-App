#include "lora_core.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace lora {
namespace {

constexpr double kPi = 3.14159265358979323846;

uint32_t chips(const Config& config) {
    return uint32_t{1} << config.spreading_factor;
}

uint32_t round_up(uint32_t n, uint32_t factor) {
    return ((n + factor - 1) / factor) * factor;
}

uint8_t header_checksum(const uint8_t* h) {
    const auto a0 = (h[0] >> 4) & 1, a1 = (h[0] >> 5) & 1;
    const auto a2 = (h[0] >> 6) & 1, a3 = (h[0] >> 7) & 1;
    const auto b0 = h[0] & 1, b1 = (h[0] >> 1) & 1;
    const auto b2 = (h[0] >> 2) & 1, b3 = (h[0] >> 3) & 1;
    const auto c0 = h[1] & 1, c1 = (h[1] >> 1) & 1;
    const auto c2 = (h[1] >> 2) & 1, c3 = (h[1] >> 3) & 1;
    return static_cast<uint8_t>(((a0 ^ a1 ^ a2 ^ a3) << 4) |
        ((a3 ^ b1 ^ b2 ^ b3 ^ c0) << 3) |
        ((a2 ^ b0 ^ b3 ^ c1 ^ c3) << 2) |
        ((a1 ^ b0 ^ b2 ^ c0 ^ c1 ^ c2) << 1) |
        (a0 ^ b1 ^ c0 ^ c1 ^ c2 ^ c3));
}

uint8_t hamming84(uint8_t x) {
    const auto d0 = x & 1, d1 = (x >> 1) & 1;
    const auto d2 = (x >> 2) & 1, d3 = (x >> 3) & 1;
    return static_cast<uint8_t>((x & 0x0f) | ((d0 ^ d1 ^ d2) << 4) |
        ((d1 ^ d2 ^ d3) << 5) | ((d0 ^ d1 ^ d3) << 6) |
        ((d0 ^ d2 ^ d3) << 7));
}

uint8_t hamming74(uint8_t x) { return static_cast<uint8_t>(hamming84(x) & 0x7f); }
uint8_t parity54(uint8_t b) {
    auto x = static_cast<uint8_t>(b ^ (b >> 2));
    x = static_cast<uint8_t>(x ^ (x >> 1));
    return static_cast<uint8_t>((b & 0x0f) | ((x << 4) & 0x10));
}
uint8_t parity64(uint8_t b) {
    const auto x = static_cast<uint8_t>(b ^ (b >> 1) ^ (b >> 2));
    const auto y = static_cast<uint8_t>(x ^ b ^ (b >> 3));
    return static_cast<uint8_t>(((x & 1) << 4) | ((y & 1) << 5) | (b & 0x0f));
}

uint16_t sx_crc(const uint8_t* data, std::size_t size) {
    uint8_t v = 0xff;
    uint16_t result = 0;
    for (std::size_t j = 0; j < size; ++j) {
        uint16_t crc = result;
        for (unsigned i = 0; i < 8; ++i)
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                 : static_cast<uint16_t>(crc << 1);
        auto t = static_cast<uint8_t>(v & 0xb8);
        t ^= t >> 4; t ^= t >> 2; t ^= t >> 1;
        v = static_cast<uint8_t>((t & 1) | (v << 1));
        result = static_cast<uint16_t>(crc ^ data[j]);
    }
    auto advance = [](uint8_t value) {
        auto t = static_cast<uint8_t>(value & 0xb8);
        t ^= t >> 4; t ^= t >> 2; t ^= t >> 1;
        return static_cast<uint8_t>((t & 1) | (value << 1));
    };
    result ^= v;
    v = advance(v);
    result ^= static_cast<uint16_t>(v) << 8;
    return result;
}

void whiten(uint8_t* buffer, std::size_t count, int bit_offset, uint8_t rdd) {
    static constexpr int offsets0[8] = {6, 4, 2, 0, -112, -114, -302, -34};
    static constexpr int offsets1[5] = {6, 4, 2, 0, -360};
    static constexpr uint64_t sequence[8] = {
        0x0102291EA751AAFFULL, 0xD24B050A8D643A17ULL,
        0x5B279B671120B8F4ULL, 0x032B37B9F6FB55A2ULL,
        0x994E0F87E95E2D16ULL, 0x7CBCFC7631984C26ULL,
        0x281C8E4F0DAEF7F9ULL, 0x1741886EB7733B15ULL};
    const int* offsets = rdd == 1 ? offsets1 : offsets0;
    for (std::size_t j = 0; j < count; ++j) {
        uint8_t x = 0;
        for (uint8_t i = 0; i < 4 + rdd; ++i) {
            const int t = (offsets[i] + static_cast<int>(j) + bit_offset + 510) % 510;
            if (sequence[t >> 6] & (uint64_t{1} << (t & 63))) x |= uint8_t{1} << i;
        }
        buffer[j] ^= x;
    }
}

void encode_fec(std::vector<uint8_t>& words, uint8_t rdd, std::size_t& co,
                std::size_t& nibble, const std::vector<uint8_t>& bytes, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i, ++nibble) {
        const uint8_t value = (nibble & 1) ? bytes[nibble >> 1] >> 4 : bytes[nibble >> 1] & 0x0f;
        switch (rdd) {
            case 1: words[co++] = parity54(value); break;
            case 2: words[co++] = parity64(value); break;
            case 3: words[co++] = hamming74(value); break;
            case 4: words[co++] = hamming84(value); break;
            default: words[co++] = value; break;
        }
    }
}

void interleave(const uint8_t* words, std::size_t count, uint16_t* symbols,
                std::size_t ppm, uint8_t rdd) {
    for (std::size_t block = 0; block < count / ppm; ++block)
        for (std::size_t k = 0; k < 4 + rdd; ++k)
            for (std::size_t m = 0; m < ppm; ++m) {
                const auto index = (m + k + ppm) % ppm;
                symbols[block * (4 + rdd) + k] |=
                    static_cast<uint16_t>(((words[block * ppm + index] >> k) & 1) << m);
            }
}

uint16_t gray_to_binary(uint16_t n) {
    n ^= n >> 8; n ^= n >> 4; n ^= n >> 2; n ^= n >> 1;
    return n;
}

uint16_t binary_to_gray(uint16_t n) { return static_cast<uint16_t>(n ^ (n >> 1)); }

void deinterleave(const uint16_t* symbols, uint8_t* words, std::size_t ppm, uint8_t rdd) {
    for (std::size_t k = 0; k < 4 + rdd; ++k)
        for (std::size_t m = 0; m < ppm; ++m) {
            const auto index = (m + k + ppm) % ppm;
            words[index] |= static_cast<uint8_t>(((symbols[k] >> m) & 1) << k);
        }
}

double ceil_div(double numerator, double denominator) {
    return std::ceil(numerator / denominator);
}

}  // namespace

DutyCycleGuard::DutyCycleGuard(uint16_t duty_cycle_permyriad)
    : duty_cycle_permyriad_{static_cast<uint16_t>(
          std::max<uint16_t>(1, std::min<uint16_t>(10000, duty_cycle_permyriad)))} {}

bool DutyCycleGuard::can_transmit(uint64_t now_ms, uint32_t airtime_us) const {
    if (airtime_us == 0) return false;
    return now_ms >= next_allowed_ms_;
}

void DutyCycleGuard::record_transmit(uint64_t now_ms, uint32_t airtime_us) {
    const uint64_t airtime_ms = (static_cast<uint64_t>(airtime_us) + 999) / 1000;
    // Off-time enforces T_off = T_air * (1/duty - 1).
    const uint64_t period_ms = (airtime_ms * 10000ULL + duty_cycle_permyriad_ - 1) /
                               duty_cycle_permyriad_;
    next_allowed_ms_ = now_ms + period_ms;
}

const std::vector<Eu868Channel>& eu868_channels() {
    // Conservative LoRaWAN EU868 defaults. The guard uses 1% even where a
    // sub-band may permit more; users must still comply with local rules.
    static const std::vector<Eu868Channel> channels{
        {"EU868-1", 868100000, Bandwidth::k125kHz, 100},
        {"EU868-2", 868300000, Bandwidth::k125kHz, 100},
        {"EU868-3", 868500000, Bandwidth::k125kHz, 100},
    };
    return channels;
}

ValidationResult validate(const Config& config) {
    if (config.frequency_hz < 1000000 || config.frequency_hz > 6000000000ULL)
        return {false, "frequency must be within HackRF tuning range"};
    if (config.spreading_factor < 7 || config.spreading_factor > 12)
        return {false, "spreading factor must be 7..12"};
    if (config.coding_rate < 1 || config.coding_rate > 4)
        return {false, "coding rate must be 1..4 (4/5..4/8)"};
    if (config.preamble_symbols < 6)
        return {false, "preamble must contain at least six symbols"};
    return {true, nullptr};
}

uint32_t symbol_duration_us(const Config& config) {
    const auto bw = static_cast<uint32_t>(config.bandwidth);
    return static_cast<uint32_t>((uint64_t{chips(config)} * 1000000ULL + bw - 1) / bw);
}

uint32_t packet_airtime_us(const Config& config, std::size_t payload_bytes) {
    if (!validate(config).valid) return 0;
    const double sf = config.spreading_factor;
    const double de = config.low_data_rate_optimize ? 1.0 : 0.0;
    const double ih = config.explicit_header ? 0.0 : 1.0;
    const double crc = config.crc ? 1.0 : 0.0;
    const double numerator = 8.0 * payload_bytes - 4.0 * sf + 28.0 + 16.0 * crc - 20.0 * ih;
    const double denominator = 4.0 * (sf - 2.0 * de);
    const double payload_symbols = 8.0 +
        std::max(ceil_div(numerator, denominator) * (config.coding_rate + 4.0), 0.0);
    const double total_symbols = config.preamble_symbols + 4.25 + payload_symbols;
    return static_cast<uint32_t>(std::ceil(total_symbols * symbol_duration_us(config)));
}

uint16_t payload_crc(const uint8_t* data, std::size_t size) {
    uint16_t crc = 0;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                 : static_cast<uint16_t>(crc << 1);
    }
    return crc;
}

std::vector<uint16_t> encode_payload(const Config& config, const uint8_t* data, std::size_t size) {
    if (!data || size == 0 || size > 255 || !validate(config).valid || !config.explicit_header) return {};
    constexpr uint8_t header_rdd = 4;
    constexpr std::size_t header_words = 5;
    constexpr std::size_t header_symbols = 8;
    const std::size_t ppm = config.spreading_factor;
    std::vector<uint8_t> bytes(data, data + size);
    if (config.crc) {
        const uint16_t crc = sx_crc(data, size);
        bytes.push_back(static_cast<uint8_t>(crc));
        bytes.push_back(static_cast<uint8_t>(crc >> 8));
    }
    const auto word_count = round_up(static_cast<uint32_t>(bytes.size() * 2 + header_words),
                                     static_cast<uint32_t>(ppm));
    const auto symbol_count = header_symbols + (word_count / ppm - 1) * (4 + config.coding_rate);
    std::vector<uint8_t> words(word_count, 0);
    std::size_t co = 0, nibble = 0;
    const uint8_t header[3] = {static_cast<uint8_t>(size),
        static_cast<uint8_t>((config.crc ? 1 : 0) | (config.coding_rate << 1)), 0};
    const uint8_t checksum = header_checksum(header);
    words[co++] = hamming84(header[0] >> 4);
    words[co++] = hamming84(header[0] & 0x0f);
    words[co++] = hamming84(header[1] & 0x0f);
    words[co++] = hamming84(checksum >> 4);
    words[co++] = hamming84(checksum & 0x0f);
    const auto first_payload_word = co;
    encode_fec(words, header_rdd, co, nibble, bytes, ppm - co);
    whiten(words.data() + first_payload_word, ppm - first_payload_word, 0, header_rdd);
    if (word_count > ppm) {
        const auto payload_start = co;
        encode_fec(words, config.coding_rate, co, nibble, bytes, word_count - ppm);
        whiten(words.data() + payload_start, word_count - ppm,
               static_cast<int>(ppm - first_payload_word), config.coding_rate);
    }
    std::vector<uint16_t> symbols(symbol_count, 0);
    interleave(words.data(), ppm, symbols.data(), ppm, header_rdd);
    if (word_count > ppm)
        interleave(words.data() + ppm, word_count - ppm, symbols.data() + header_symbols,
                   ppm, config.coding_rate);
    for (auto& symbol : symbols)
        symbol = static_cast<uint16_t>(gray_to_binary(symbol) << (config.spreading_factor - ppm));
    return symbols;
}

DecodeResult decode_payload_symbols(const Config& config, const uint16_t* symbols, std::size_t count) {
    DecodeResult result;
    if (!symbols || count < 8 || !validate(config).valid || !config.explicit_header) return result;
    const std::size_t ppm = config.spreading_factor;
    std::vector<uint16_t> gray(count);
    for (std::size_t i = 0; i < count; ++i) gray[i] = binary_to_gray(symbols[i]);

    std::vector<uint8_t> words(ppm, 0);
    deinterleave(gray.data(), words.data(), ppm, 4);
    whiten(words.data() + 5, ppm - 5, 0, 4);
    const uint8_t payload_size = static_cast<uint8_t>((words[0] & 0x0f) << 4 | (words[1] & 0x0f));
    const uint8_t flags = words[2] & 0x0f;
    const uint8_t rdd = static_cast<uint8_t>((flags >> 1) & 0x07);
    const bool has_crc = flags & 1;
    const uint8_t header[3] = {payload_size, flags, 0};
    const uint8_t expected_header_checksum = static_cast<uint8_t>((words[3] & 0x0f) << 4 | (words[4] & 0x0f));
    if (payload_size == 0 || rdd < 1 || rdd > 4 || header_checksum(header) != expected_header_checksum)
        return result;

    const std::size_t byte_count = payload_size + (has_crc ? 2 : 0);
    const std::size_t nibble_count = byte_count * 2;
    std::vector<uint8_t> nibbles;
    nibbles.reserve(nibble_count);
    for (std::size_t i = 5; i < ppm && nibbles.size() < nibble_count; ++i)
        nibbles.push_back(words[i] & 0x0f);

    std::size_t symbol_offset = 8;
    int whitening_offset = static_cast<int>(ppm - 5);
    while (nibbles.size() < nibble_count) {
        if (symbol_offset + 4 + rdd > count) return result;
        std::fill(words.begin(), words.end(), 0);
        deinterleave(gray.data() + symbol_offset, words.data(), ppm, rdd);
        whiten(words.data(), ppm, whitening_offset, rdd);
        for (std::size_t i = 0; i < ppm && nibbles.size() < nibble_count; ++i)
            nibbles.push_back(words[i] & 0x0f);
        whitening_offset += ppm;
        symbol_offset += 4 + rdd;
    }

    std::vector<uint8_t> bytes(byte_count);
    for (std::size_t i = 0; i < byte_count; ++i)
        bytes[i] = static_cast<uint8_t>(nibbles[i * 2] | (nibbles[i * 2 + 1] << 4));
    result.payload.assign(bytes.begin(), bytes.begin() + payload_size);
    result.crc_ok = !has_crc || (bytes[payload_size] == static_cast<uint8_t>(sx_crc(result.payload.data(), result.payload.size())) &&
                                 bytes[payload_size + 1] == static_cast<uint8_t>(sx_crc(result.payload.data(), result.payload.size()) >> 8));
    result.valid = result.crc_ok;
    return result;
}

std::vector<Complex8> make_symbol(const Config& config, uint16_t symbol, bool upchirp) {
    if (!validate(config).valid) return {};
    const uint32_t n_chips = chips(config);
    symbol &= static_cast<uint16_t>(n_chips - 1);
    std::vector<Complex8> result(n_chips);
    for (uint32_t n = 0; n < n_chips; ++n) {
        const double shifted = static_cast<double>((n + symbol) % n_chips);
        const double direction = upchirp ? 1.0 : -1.0;
        // Discrete baseband chirp, centered about DC. Modulo phase makes the
        // frequency wrap at the LoRa bandwidth edge.
        const double phase = direction * 2.0 * kPi *
            (shifted * shifted / (2.0 * n_chips) - shifted / 2.0);
        result[n] = {
            static_cast<int8_t>(std::lround(120.0 * std::cos(phase))),
            static_cast<int8_t>(std::lround(120.0 * std::sin(phase))),
        };
    }
    return result;
}

Detection detect_symbol(const Config& config, const Complex8* samples, std::size_t count) {
    if (!samples || !validate(config).valid || count != chips(config)) return {};
    const auto reference = make_symbol(config, 0, true);
    const std::size_t bins = count;
    double best = -1.0;
    double second = -1.0;
    std::size_t best_bin = 0;

    for (std::size_t k = 0; k < bins; ++k) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t n = 0; n < count; ++n) {
            // samples * conjugate(upchirp) performs dechirping.
            const double ar = samples[n].i;
            const double ai = samples[n].q;
            const double br = reference[n].i / 120.0;
            const double bi = -reference[n].q / 120.0;
            const double dr = ar * br - ai * bi;
            const double di = ar * bi + ai * br;
            const double angle = -2.0 * kPi * k * n / count;
            re += dr * std::cos(angle) - di * std::sin(angle);
            im += dr * std::sin(angle) + di * std::cos(angle);
        }
        const double power = re * re + im * im;
        if (power > best) {
            second = best;
            best = power;
            best_bin = k;
        } else if (power > second) {
            second = power;
        }
    }
    const float confidence = best > 0.0
        ? static_cast<float>((best - std::max(0.0, second)) / best)
        : 0.0f;
    return {confidence > 0.20f, static_cast<uint16_t>(best_bin), confidence};
}

std::string describe(const Config& config) {
    std::ostringstream out;
    out << config.frequency_hz << " Hz, BW " << static_cast<uint32_t>(config.bandwidth)
        << " Hz, SF" << unsigned(config.spreading_factor) << ", CR 4/"
        << unsigned(config.coding_rate + 4) << ", sync 0x" << std::hex
        << unsigned(config.sync_word);
    return out.str();
}

}  // namespace lora

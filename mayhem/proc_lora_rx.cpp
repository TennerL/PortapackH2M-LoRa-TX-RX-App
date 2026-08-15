#include "proc_lora_rx.hpp"

#include "dsp_fft.hpp"
#include "event_m4.hpp"
#include "portapack_shared_memory.hpp"
#include "sine_table_int8.hpp"

#include <algorithm>
#include <cstring>
#include <memory>

namespace {
uint16_t gray(uint16_t n) { return static_cast<uint16_t>(n ^ (n >> 1)); }

uint8_t hamming84(uint8_t x) {
    const auto d0=x&1, d1=(x>>1)&1, d2=(x>>2)&1, d3=(x>>3)&1;
    return static_cast<uint8_t>((x&15)|((d0^d1^d2)<<4)|((d1^d2^d3)<<5)|
        ((d0^d1^d3)<<6)|((d0^d2^d3)<<7));
}

uint8_t fec_nibble(uint8_t word, uint8_t rdd, uint8_t* error_distance = nullptr) {
    const uint8_t mask = static_cast<uint8_t>((uint16_t{1} << (4+rdd))-1);
    uint8_t best=word&15, best_distance=9;
    for (uint8_t n=0;n<16;++n) {
        // LoRa CR 4/5 is not a truncation of the CR 4/8 Hamming code.
        // Its fifth bit is even parity across all four data bits.
        uint8_t encoded = rdd == 1
            ? static_cast<uint8_t>(n | (((((n >> 0) ^ (n >> 1) ^
                                            (n >> 2) ^ (n >> 3)) & 1)) << 4))
            : hamming84(n);
        if (rdd < 4) encoded &= mask;
        uint8_t diff=static_cast<uint8_t>((word^encoded)&mask), distance=0;
        while (diff) { distance += diff&1; diff >>= 1; }
        if (distance < best_distance) { best_distance=distance; best=n; }
    }
    if (error_distance) *error_distance = best_distance;
    return best;
}

uint8_t header_checksum(const uint8_t* h) {
    const auto a0 = (h[0] >> 4) & 1, a1 = (h[0] >> 5) & 1;
    const auto a2 = (h[0] >> 6) & 1, a3 = (h[0] >> 7) & 1;
    const auto b0 = h[0] & 1, b1 = (h[0] >> 1) & 1;
    const auto b2 = (h[0] >> 2) & 1, b3 = (h[0] >> 3) & 1;
    const auto c0 = h[1] & 1, c1 = (h[1] >> 1) & 1;
    const auto c2 = (h[1] >> 2) & 1, c3 = (h[1] >> 3) & 1;
    return static_cast<uint8_t>(((a0 ^ a1 ^ a2 ^ a3) << 4) |
        ((a3 ^ b1 ^ b2 ^ b3 ^ c0) << 3) | ((a2 ^ b0 ^ b3 ^ c1 ^ c3) << 2) |
        ((a1 ^ b0 ^ b2 ^ c0 ^ c1 ^ c2) << 1) | (a0 ^ b1 ^ c0 ^ c1 ^ c2 ^ c3));
}

uint16_t sx_crc(const uint8_t* data, size_t size) {
    uint8_t v = 0xff;
    uint16_t result = 0;
    for (size_t j = 0; j < size; ++j) {
        uint16_t crc = result;
        for (unsigned i = 0; i < 8; ++i)
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
        auto t = static_cast<uint8_t>(v & 0xb8); t ^= t >> 4; t ^= t >> 2; t ^= t >> 1;
        v = static_cast<uint8_t>((t & 1) | (v << 1));
        result = static_cast<uint16_t>(crc ^ data[j]);
    }
    auto advance = [](uint8_t x) { auto t = static_cast<uint8_t>(x & 0xb8); t ^= t >> 4; t ^= t >> 2; t ^= t >> 1; return static_cast<uint8_t>((t & 1) | (x << 1)); };
    result ^= v; v = advance(v); result ^= static_cast<uint16_t>(v) << 8;
    return result;
}

void whiten(uint8_t* buffer, size_t count, int bit_offset, uint8_t rdd) {
    static constexpr int offsets0[8] = {6, 4, 2, 0, -112, -114, -302, -34};
    static constexpr int offsets1[5] = {6, 4, 2, 0, -360};
    static constexpr uint64_t sequence[8] = {0x0102291EA751AAFFULL, 0xD24B050A8D643A17ULL,
        0x5B279B671120B8F4ULL, 0x032B37B9F6FB55A2ULL, 0x994E0F87E95E2D16ULL,
        0x7CBCFC7631984C26ULL, 0x281C8E4F0DAEF7F9ULL, 0x1741886EB7733B15ULL};
    const int* offsets = rdd == 1 ? offsets1 : offsets0;
    for (size_t j = 0; j < count; ++j) {
        uint8_t x = 0;
        for (uint8_t i = 0; i < 4 + rdd; ++i) {
            const int t = (offsets[i] + static_cast<int>(j) + bit_offset + 510) % 510;
            if (sequence[t >> 6] & (uint64_t{1} << (t & 63))) x |= uint8_t{1} << i;
        }
        buffer[j] ^= x;
    }
}

void deinterleave(const uint16_t* symbols, uint8_t* words, size_t ppm, uint8_t rdd,
                  uint8_t symbol_shift = 0) {
    std::memset(words, 0, ppm);
    for (size_t k = 0; k < 4 + rdd; ++k)
        for (size_t m = 0; m < ppm; ++m) {
            const auto index = (m + k + ppm) % ppm;
            // The explicit header always uses SF-2 effective bits. Semtech
            // rounds before removing its two LSB padding bits.
            const uint16_t reduced = symbol_shift
                ? static_cast<uint16_t>((symbols[k] + (uint16_t{1} << (symbol_shift - 1))) >> symbol_shift)
                : symbols[k];
            words[index] |= static_cast<uint8_t>(((gray(reduced) >> m) & 1) << k);
        }
}

int distance(uint16_t a, uint16_t b, uint16_t n) {
    int d = static_cast<int>(a) - static_cast<int>(b);
    if (d > n / 2) d -= n;
    if (d < -static_cast<int>(n / 2)) d += n;
    return d;
}
}

void LoRaRxProcessor::execute(const buffer_c8_t& buffer) {
    if (!configured_) return;
    // DMA buffers are multiples of eight samples. Jump directly between the
    // retained samples instead of spending M4 cycles visiting seven samples
    // that will be discarded.
    for (size_t n = 0; n < buffer.count; n += lora_app::hardware_oversample) {
        if (skip_samples_) { --skip_samples_; continue; }
        if (state_ == State::Quarter) {
            if (++sample_index_ >= window_samples_) { state_ = State::Data; reset_window(); }
            continue;
        }
        const int16_t sample_i=buffer.p[n].real();
        const int16_t sample_q=buffer.p[n].imag();
        raw_power_ += static_cast<uint32_t>(sample_i*sample_i + sample_q*sample_q);
        ++raw_power_samples_;
        const uint8_t p = static_cast<uint8_t>(phase_ >> 24);
        const int16_t ci = sine_table_i8[static_cast<uint8_t>(p + 64)], cq = -sine_table_i8[p];
        if ((sample_index_ % fft_stride_) == 0 && fft_index_ < fft_size_) {
            const int16_t di = sample_i * ci - sample_q * cq;
            const int16_t dq = sample_i * cq + sample_q * ci;
            const int16_t ii = sample_i * ci + sample_q * cq;
            const int16_t iq = -sample_i * cq + sample_q * ci;
            const bool down_window = state_ == State::Down0 || state_ == State::Down1;
            if (fft_size_ == 128)
                dechirped_128_[fft_index_] = down_window ? complex16_t{ii,iq} : complex16_t{di,dq};
            else
                dechirped_256_[fft_index_] = down_window ? complex16_t{ii,iq} : complex16_t{di,dq};
            dechirped_power_ += static_cast<uint64_t>(static_cast<int32_t>(di)*di) + static_cast<uint64_t>(static_cast<int32_t>(dq)*dq);
            ++fft_index_;
        }
        phase_ += phase_delta_; phase_delta_ += phase_delta_step_;
        if (++sample_index_ >= window_samples_) finish_symbol();
    }
}

void LoRaRxProcessor::reset_window() {
    sample_index_ = 0; phase_ = 0; fft_index_ = 0; dechirped_power_ = 0;
    phase_delta_ = -(int64_t{1} << 31) * lora_app::bandwidth / lora_app::sample_rate;
    phase_delta_step_ = (int64_t{1} << 32) * lora_app::bandwidth /
        (static_cast<int64_t>(symbol_samples_) * lora_app::sample_rate);
    window_samples_ = state_ == State::Quarter ? symbol_samples_ / 4 : symbol_samples_;
}

void LoRaRxProcessor::reset_receiver() {
    state_ = State::Search; preamble_run_ = 0; preamble_reported_ = false;
    symbol_count_ = expected_symbols_ = 0; skip_samples_ = 0;
    aligned_reference_pending_ = false; symbol_sign_ = 1; data_bin_correction_ = 0; reset_window();
}

void LoRaRxProcessor::diagnostic(uint8_t stage, int value, uint8_t confidence) {
    event_.type = lora_app::EventMessage::Type::Diagnostic;
    event_.value = static_cast<uint16_t>((static_cast<uint16_t>(stage) << 8) |
        static_cast<uint8_t>(value));
    event_.confidence = confidence;
    shared_memory.application_queue.push(event_);
}

void LoRaRxProcessor::finish_symbol() {
    float pn = 0, pi = 0; uint16_t bn = 0, bi = 0;
    auto scan = [](auto& spectrum, float& peak, uint16_t& bin) {
        for (uint16_t k = 0; k < spectrum.size(); ++k) {
            const float p = spectrum[k].real()*spectrum[k].real() + spectrum[k].imag()*spectrum[k].imag();
            if (p > peak) { peak = p; bin = k; }
        }
    };
    if (fft_index_ == fft_size_) {
        if (fft_size_ == 128) {
            fft_swap(dechirped_128_, spectrum_128_); fft_c_preswapped(spectrum_128_, 0, 7); scan(spectrum_128_, pn, bn);
        } else {
            fft_swap(dechirped_256_, spectrum_256_); fft_c_preswapped(spectrum_256_, 0, 8); scan(spectrum_256_, pn, bn);
        }
    }
    // The sole transform contains the downchirp result only in SFD states.
    if (state_ == State::Down0 || state_ == State::Down1) { pi = pn; bi = bn; pn = 0; bn = 0; }
    const float peak = std::max(pn, pi), total = static_cast<float>(dechirped_power_) * fft_size_;
    const uint8_t confidence = total <= 0 ? 0 : static_cast<uint8_t>(std::min(255.0f, peak*255.0f/total));
    max_confidence_ = std::max(max_confidence_, confidence);
    if (++telemetry_symbols_ >= 488) {
        event_.type = lora_app::EventMessage::Type::Symbol;
        event_.value = raw_power_samples_ ? static_cast<uint16_t>(
            std::min<uint64_t>(65535, raw_power_ / raw_power_samples_)) : 0;
        event_.confidence = max_confidence_;
        shared_memory.application_queue.push(event_); telemetry_symbols_ = 0; max_confidence_ = 0;
        raw_power_ = 0; raw_power_samples_ = 0;
    }
    const uint16_t up_bin = up_is_normal_ ? bn : bi;
    const float up_peak = up_is_normal_ ? pn : pi, down_peak = up_is_normal_ ? pi : pn;
    const uint16_t nbin = fft_size_;

    if (state_ == State::Search) {
        const bool normal = true; const uint16_t bin = bn;
        if (confidence > 80 && (preamble_run_ == 0 || (normal == up_is_normal_ && std::abs(distance(bin,last_bin_,nbin)) <= 1))) ++preamble_run_;
        else preamble_run_ = confidence > 80 ? 1 : 0;
        up_is_normal_ = normal; last_bin_ = bin;
        if (preamble_run_ >= 6) {
            preamble_bin_ = bin;
            skip_samples_ = ((nbin - bin) % nbin) * fft_stride_;
            state_ = State::Sync0;
            aligned_reference_pending_ = true;
            event_.type = lora_app::EventMessage::Type::Activity; event_.value = preamble_run_; event_.confidence = confidence;
            shared_memory.application_queue.push(event_);
        }
        reset_window(); return;
    }

    const int rel = distance(up_bin, preamble_bin_, nbin);
    switch (state_) {
        case State::Sync0: {
            // The first complete window after the timing correction is still
            // a programmable preamble symbol.  It supplies the new CFO-only
            // bin reference; the old bin also contained the original timing
            // offset and must not be reused for sync or payload symbols.
            if (aligned_reference_pending_) {
                preamble_bin_ = up_bin;
                aligned_reference_pending_ = false;
                break;
            }
            if (std::abs(rel) <= 2) break; // remaining programmable preamble
            const int sync0 = static_cast<int>((sync_word_ >> 4) & 0x0f) * 8;
            if (std::abs(std::abs(rel) - sync0) <= 2) {
                symbol_sign_ = rel < 0 ? -1 : 1;
                state_ = State::Sync1;
            } else { diagnostic(1, rel, confidence); reset_receiver(); }
            break;
        }
        case State::Sync1: {
            const int sync1 = static_cast<int>(sync_word_ & 0x0f) * 8;
            if (std::abs(rel - symbol_sign_ * sync1) <= 2) state_ = State::Down0;
            else { diagnostic(2, rel, confidence); reset_receiver(); }
            break;
        }
        case State::Down0:
            if (down_peak > 0 && confidence >= 45) state_ = State::Down1;
            else { diagnostic(3, bi, confidence); reset_receiver(); }
            break;
        case State::Down1:
            if (down_peak > 0 && confidence >= 45) state_ = State::Quarter;
            else { diagnostic(4, bi, confidence); reset_receiver(); }
            break;
        case State::Data: {
            if (confidence < 35 || symbol_count_ >= symbols_.size()) { reset_receiver(); break; }
            int value = symbol_sign_ * distance(up_bin, preamble_bin_, nbin);
            value %= nbin; if (value < 0) value += nbin;
            symbols_[symbol_count_++] = static_cast<uint16_t>(value);
            if (symbol_count_ == 8 && !decode_header()) { diagnostic(5, symbols_[0], confidence); reset_receiver(); }
            else if (expected_symbols_ && symbol_count_ >= expected_symbols_) { decode_packet(); reset_receiver(); }
            break;
        }
        default: break;
    }
    reset_window();
}

bool LoRaRxProcessor::decode_header() {
    const uint8_t header_ppm = sf_ - 2;
    uint8_t words[12]{};
    // Residual CFO and fractional timing are indistinguishable by one FFT bin.
    // Resolve that ambiguity using the protected explicit-header checksum.
    bool found = false;
    for (int correction = -3; correction <= 3 && !found; ++correction) {
        uint16_t corrected[8];
        const int modulus = 1 << sf_;
        for (size_t i = 0; i < 8; ++i) {
            int v = static_cast<int>(symbols_[i]) + correction;
            v %= modulus; if (v < 0) v += modulus;
            corrected[i] = static_cast<uint16_t>(v);
        }
        deinterleave(corrected, words, header_ppm, 4, 2);
        const uint8_t size = static_cast<uint8_t>((words[0]&15)<<4 | (words[1]&15));
        const uint8_t flags = words[2]&15;
        const uint8_t rdd = (flags>>1)&7;
        const uint8_t h[3] = {size, flags, 0};
        if (size && size <= 250 && rdd >= 1 && rdd <= 4 &&
            header_checksum(h) == static_cast<uint8_t>((words[3]&15)<<4 | (words[4]&15))) {
            payload_size_ = size; coding_rate_ = rdd; has_crc_ = flags&1;
            data_bin_correction_ = static_cast<int8_t>(correction);
            found = true;
        }
    }
    if (!found) return false;
    const uint16_t payload_nibbles = static_cast<uint16_t>((payload_size_ + (has_crc_ ? 2 : 0)) * 2);
    const uint16_t payload_blocks = static_cast<uint16_t>((payload_nibbles + sf_ - 1) / sf_);
    expected_symbols_ = static_cast<uint16_t>(8 + payload_blocks * (4 + coding_rate_));
    event_.type = lora_app::EventMessage::Type::FrameStage;
    event_.value = payload_size_;
    event_.confidence = coding_rate_;
    shared_memory.application_queue.push(event_);
    return expected_symbols_ <= symbols_.size();
}

void LoRaRxProcessor::decode_packet() {
    const size_t needed=(payload_size_+(has_crc_?2:0))*2;
    const size_t byte_count=needed/2;
    uint8_t nibbles[504]{}; size_t nc=0, so=8; int wo=0;
    int previous_delta = 0;
    const int modulus = 1 << sf_;
    while (nc < needed && so + 4 + coding_rate_ <= symbol_count_) {
        uint8_t words[12]{}, best_words[12]{};
        uint16_t best_score = 0xffff;
        int best_delta = previous_delta;
        // Fractional timing/CFO can move the optimum FFT bin by one count as
        // a frame progresses. Select a small per-block correction using the
        // protected Hamming codewords instead of forcing the header offset on
        // the complete payload.
        for (int delta = -2; delta <= 2; ++delta) {
            uint16_t corrected[8]{};
            for (size_t i = 0; i < 4 + coding_rate_; ++i) {
                int v = static_cast<int>(symbols_[so+i]) + data_bin_correction_ + delta;
                v %= modulus; if (v < 0) v += modulus;
                corrected[i] = static_cast<uint16_t>(v);
            }
            deinterleave(corrected, words, sf_, coding_rate_);
            whiten(words, sf_, wo, coding_rate_);
            uint16_t score = 0;
            for (size_t i = 0; i < sf_; ++i) {
                uint8_t error_distance = 0;
                fec_nibble(words[i], coding_rate_, &error_distance);
                score += error_distance;
            }
            // With CR 4/5, parity scores often tie. Prefer continuity with
            // the preceding payload block instead of whichever candidate
            // happened to be visited first.
            if (score < best_score ||
                (score == best_score &&
                 std::abs(delta - previous_delta) <
                     std::abs(best_delta - previous_delta))) {
                best_score = score;
                best_delta = delta;
                std::memcpy(best_words, words, sf_);
            }
        }
        previous_delta = best_delta;
        for (size_t i=0;i<sf_ && nc<needed;++i)
            nibbles[nc++]=fec_nibble(best_words[i],coding_rate_);
        wo += sf_; so += 4 + coding_rate_;
    }
    if (nc < needed) return;
    uint8_t bytes[252]{};
    for (size_t i=0;i<byte_count;++i) bytes[i]=static_cast<uint8_t>(nibbles[i*2] | nibbles[i*2+1]<<4);
    uint16_t crc=sx_crc(bytes,payload_size_);
    bool valid=!has_crc_ || (bytes[payload_size_]==(crc&255) && bytes[payload_size_+1]==(crc>>8));

    // A short packet often has one stable residual frequency offset. If the
    // locally tracked path missed the CRC, retry the complete payload at each
    // nearby constant bin and let the packet CRC select an unambiguous path.
    if (!valid && has_crc_) {
        uint8_t trial_nibbles[504]{};
        uint8_t trial_bytes[252]{};
        for (int delta = -3; delta <= 3 && !valid; ++delta) {
            size_t trial_nc = 0, trial_so = 8;
            int trial_wo = 0;
            while (trial_nc < needed &&
                   trial_so + 4 + coding_rate_ <= symbol_count_) {
                uint16_t corrected[8]{};
                uint8_t trial_words[12]{};
                for (size_t i = 0; i < 4 + coding_rate_; ++i) {
                    int v = static_cast<int>(symbols_[trial_so + i]) +
                            data_bin_correction_ + delta;
                    v %= modulus;
                    if (v < 0) v += modulus;
                    corrected[i] = static_cast<uint16_t>(v);
                }
                deinterleave(corrected, trial_words, sf_, coding_rate_);
                whiten(trial_words, sf_, trial_wo, coding_rate_);
                for (size_t i = 0; i < sf_ && trial_nc < needed; ++i)
                    trial_nibbles[trial_nc++] =
                        fec_nibble(trial_words[i], coding_rate_);
                trial_wo += sf_;
                trial_so += 4 + coding_rate_;
            }
            if (trial_nc < needed) continue;
            for (size_t i = 0; i < byte_count; ++i)
                trial_bytes[i] = static_cast<uint8_t>(
                    trial_nibbles[i * 2] | trial_nibbles[i * 2 + 1] << 4);
            crc = sx_crc(trial_bytes, payload_size_);
            if (trial_bytes[payload_size_] == (crc & 255) &&
                trial_bytes[payload_size_ + 1] == (crc >> 8)) {
                std::memcpy(bytes, trial_bytes, byte_count);
                valid = true;
            }
        }
    }

    // CR 4/5 cannot reliably choose a bin from parity alone. For short
    // packets, pre-decode all five nearby choices per interleaving block and
    // exhaustively test their combinations against the packet CRC. Nine
    // blocks is at most 5^9 candidates and keeps runtime and RAM bounded.
    if (!valid && has_crc_ && coding_rate_ == 1) {
        const size_t block_count = (needed + sf_ - 1) / sf_;
        if (block_count <= 9) {
            uint8_t variants[9][5][12]{};
            for (size_t block = 0; block < block_count; ++block) {
                const size_t block_so = 8 + block * (4 + coding_rate_);
                for (int choice = 0; choice < 5; ++choice) {
                    uint16_t corrected[8]{};
                    const int delta = choice - 2;
                    for (size_t i = 0; i < 4 + coding_rate_; ++i) {
                        int v = static_cast<int>(symbols_[block_so + i]) +
                                data_bin_correction_ + delta;
                        v %= modulus;
                        if (v < 0) v += modulus;
                        corrected[i] = static_cast<uint16_t>(v);
                    }
                    deinterleave(corrected, variants[block][choice], sf_,
                                 coding_rate_);
                    whiten(variants[block][choice], sf_,
                           static_cast<int>(block * sf_), coding_rate_);
                    for (size_t i = 0; i < sf_; ++i)
                        variants[block][choice][i] =
                            fec_nibble(variants[block][choice][i], coding_rate_);
                }
            }

            uint32_t combinations = 1;
            for (size_t i = 0; i < block_count; ++i) combinations *= 5;
            uint8_t search_nibbles[504]{};
            uint8_t search_bytes[252]{};
            for (uint32_t candidate = 0; candidate < combinations && !valid;
                 ++candidate) {
                uint32_t digits = candidate;
                size_t out = 0;
                for (size_t block = 0; block < block_count; ++block) {
                    const uint8_t choice = static_cast<uint8_t>(digits % 5);
                    digits /= 5;
                    for (size_t i = 0; i < sf_ && out < needed; ++i)
                        search_nibbles[out++] = variants[block][choice][i];
                }
                for (size_t i = 0; i < byte_count; ++i)
                    search_bytes[i] = static_cast<uint8_t>(
                        search_nibbles[i * 2] |
                        search_nibbles[i * 2 + 1] << 4);
                crc = sx_crc(search_bytes, payload_size_);
                if (search_bytes[payload_size_] == (crc & 255) &&
                    search_bytes[payload_size_ + 1] == (crc >> 8)) {
                    std::memcpy(bytes, search_bytes, byte_count);
                    valid = true;
                }
            }
        }
    }
    std::memcpy(shared_memory.bb_data.data, bytes, payload_size_);
    if (valid) {
        event_.type=lora_app::EventMessage::Type::Packet; event_.value=payload_size_; event_.confidence=255;
    } else { event_.type=lora_app::EventMessage::Type::CrcError; event_.value=payload_size_; event_.confidence=0; }
    shared_memory.application_queue.push(event_);
}

void LoRaRxProcessor::on_message(const Message* const message) {
    if (message->id != Message::ID::TestAppPacket) return;
    const auto& c=*reinterpret_cast<const lora_app::ConfigMessage*>(message);
    if (c.command != lora_app::Command::ConfigureRx || c.sf < 7 || c.sf > 12) return;
    sf_=c.sf; sync_word_=c.sync;
    symbol_samples_=(uint32_t{1}<<sf_)*lora_app::oversample; fft_size_=sf_==7?128:256;
    fft_stride_=symbol_samples_/fft_size_; configured_=true; max_confidence_=0; telemetry_symbols_=0; reset_receiver();
    raw_decimation_phase_=0;
}

int main() { EventDispatcher dispatcher{std::make_unique<LoRaRxProcessor>()}; dispatcher.run(); return 0; }

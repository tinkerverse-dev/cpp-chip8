#include "chip8.hpp"

#include <algorithm>
#include <cstring>

namespace chip8 {

namespace {

constexpr std::array<uint8_t, 80> FONTSET = {
    0xF0, 0x90, 0x90, 0x90, 0xF0,
    0x20, 0x60, 0x20, 0x20, 0x70,
    0xF0, 0x10, 0xF0, 0x80, 0xF0,
    0xF0, 0x10, 0xF0, 0x10, 0xF0,
    0x90, 0x90, 0xF0, 0x10, 0x10,
    0xF0, 0x80, 0xF0, 0x10, 0xF0,
    0xF0, 0x80, 0xF0, 0x90, 0xF0,
    0xF0, 0x10, 0x20, 0x40, 0x40,
    0xF0, 0x90, 0xF0, 0x90, 0xF0,
    0xF0, 0x90, 0xF0, 0x10, 0xF0,
    0xF0, 0x90, 0xF0, 0x90, 0x90,
    0xE0, 0x90, 0xE0, 0x90, 0xE0,
    0xF0, 0x80, 0x80, 0x80, 0xF0,
    0xE0, 0x90, 0x90, 0x90, 0xE0,
    0xF0, 0x80, 0xF0, 0x80, 0xF0,
    0xF0, 0x80, 0xF0, 0x80, 0x80
};

uint8_t next_random_byte(uint32_t& state) {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = (x == 0U) ? 0x6C8E9CF5U : x;
    return static_cast<uint8_t>(state & 0xFFU);
}

uint32_t fnv1a_32(const uint8_t* data, size_t len) {
    uint32_t h = 2166136261U;
    for (size_t i = 0U; i < len; i++) {
        h ^= data[i];
        h *= 16777619U;
    }
    return h;
}

}  // namespace

Chip8::Chip8() {
    reset();
}

void Chip8::reset() {
    memory.fill(0U);
    v.fill(0U);
    index_reg = 0U;
    pc = ROM_START;
    stack.fill(0U);
    sp = 0U;
    delay_timer = 0U;
    sound_timer = 0U;
    keypad.fill(0U);
    display.fill(0U);
    halted_for_key = false;
    std::copy(FONTSET.begin(), FONTSET.end(), memory.begin() + FONT_BASE);
}

bool Chip8::load_rom(const std::vector<uint8_t>& rom, uint16_t start_addr) {
    if (rom.empty() || start_addr >= MEMORY_SIZE || rom.size() > (MEMORY_SIZE - start_addr)) {
        return false;
    }
    reset();
    std::copy_n(rom.begin(), rom.size(), memory.begin() + start_addr);
    pc = start_addr;
    return true;
}

uint16_t Chip8::fetch_opcode() const {
    if (static_cast<size_t>(pc) + 1U >= MEMORY_SIZE) {
        return 0U;
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(memory[pc]) << 8) | memory[pc + 1U]);
}

void Chip8::tick_timers() {
    if (delay_timer > 0U) {
        delay_timer--;
    }
    if (sound_timer > 0U) {
        sound_timer--;
    }
}

void Chip8::step() {
    uint16_t op = fetch_opcode();
    pc = static_cast<uint16_t>((pc + 2U) & 0x0FFFU);

    uint16_t nnn = op & 0x0FFFU;
    uint8_t nn = static_cast<uint8_t>(op & 0x00FFU);
    uint8_t n = static_cast<uint8_t>(op & 0x000FU);
    size_t x = static_cast<size_t>((op >> 8) & 0x0FU);
    size_t y = static_cast<size_t>((op >> 4) & 0x0FU);

    auto skip_next = [this]() {
        pc = static_cast<uint16_t>((pc + 2U) & 0x0FFFU);
    };

    switch (op & 0xF000U) {
        case 0x0000U:
            if (op == 0x00E0U) {
                display.fill(0U);
            } else if (op == 0x00EEU && sp > 0U) {
                sp--;
                pc = stack[sp];
            }
            break;
        case 0x1000U:
            pc = nnn;
            break;
        case 0x2000U:
            if (sp < stack.size()) {
                stack[sp++] = pc;
                pc = nnn;
            }
            break;
        case 0x3000U:
            if (v[x] == nn) skip_next();
            break;
        case 0x4000U:
            if (v[x] != nn) skip_next();
            break;
        case 0x5000U:
            if (n == 0U && v[x] == v[y]) skip_next();
            break;
        case 0x6000U:
            v[x] = nn;
            break;
        case 0x7000U:
            v[x] = static_cast<uint8_t>(v[x] + nn);
            break;
        case 0x8000U:
            switch (n) {
                case 0x0U: v[x] = v[y]; break;
                case 0x1U: v[x] |= v[y]; break;
                case 0x2U: v[x] &= v[y]; break;
                case 0x3U: v[x] ^= v[y]; break;
                case 0x4U: {
                    uint16_t sum = static_cast<uint16_t>(v[x]) + static_cast<uint16_t>(v[y]);
                    uint8_t carry = (sum > 0xFFU) ? 1U : 0U;
                    v[x] = static_cast<uint8_t>(sum & 0xFFU);
                    v[0xFU] = carry;
                    break;
                }
                case 0x5U: {
                    uint8_t flag = (v[x] >= v[y]) ? 1U : 0U;
                    v[x] = static_cast<uint8_t>(v[x] - v[y]);
                    v[0xFU] = flag;
                    break;
                }
                case 0x6U: {
                    uint8_t src = quirks.shift_uses_vy ? v[y] : v[x];
                    uint8_t lsb = src & 0x01U;
                    v[x] = static_cast<uint8_t>(src >> 1);
                    v[0xFU] = lsb;
                    break;
                }
                case 0x7U: {
                    uint8_t flag = (v[y] >= v[x]) ? 1U : 0U;
                    v[x] = static_cast<uint8_t>(v[y] - v[x]);
                    v[0xFU] = flag;
                    break;
                }
                case 0xEU: {
                    uint8_t src = quirks.shift_uses_vy ? v[y] : v[x];
                    uint8_t msb = (src >> 7) & 0x01U;
                    v[x] = static_cast<uint8_t>(src << 1);
                    v[0xFU] = msb;
                    break;
                }
                default: break;
            }
            break;
        case 0x9000U:
            if (n == 0U && v[x] != v[y]) skip_next();
            break;
        case 0xA000U:
            index_reg = nnn;
            break;
        case 0xB000U:
            pc = static_cast<uint16_t>((nnn + (quirks.jump_bnnn_uses_vx ? v[x] : v[0])) & 0x0FFFU);
            break;
        case 0xC000U:
            v[x] = static_cast<uint8_t>(next_random_byte(rng_state) & nn);
            break;
        case 0xD000U: {
            size_t ox = v[x] % DISPLAY_WIDTH;
            size_t oy = v[y] % DISPLAY_HEIGHT;
            v[0xFU] = 0U;
            for (uint8_t row = 0U; row < n; row++) {
                size_t py = oy + row;
                if (py >= DISPLAY_HEIGHT) break;
                uint16_t addr = static_cast<uint16_t>((index_reg + row) & 0x0FFFU);
                uint8_t sprite = memory[addr];
                for (size_t bit = 0U; bit < 8U; bit++) {
                    if (((sprite >> (7U - bit)) & 1U) == 0U) continue;
                    size_t px = ox + bit;
                    if (px >= DISPLAY_WIDTH) break;
                    size_t pidx = py * DISPLAY_WIDTH + px;
                    if (display[pidx] == 1U) {
                        v[0xFU] = 1U;
                    }
                    display[pidx] ^= 1U;
                }
            }
            break;
        }
        case 0xE000U:
            if (nn == 0x9EU) {
                if (keypad[v[x] & 0x0FU] != 0U) skip_next();
            } else if (nn == 0xA1U) {
                if (keypad[v[x] & 0x0FU] == 0U) skip_next();
            }
            break;
        case 0xF000U:
            switch (nn) {
                case 0x07U: v[x] = delay_timer; break;
                case 0x0AU: {
                    bool pressed = false;
                    for (size_t k = 0U; k < 16U; k++) {
                        if (keypad[k] != 0U) {
                            v[x] = static_cast<uint8_t>(k);
                            pressed = true;
                            halted_for_key = false;
                            break;
                        }
                    }
                    if (!pressed) {
                        halted_for_key = true;
                        pc = static_cast<uint16_t>((pc - 2U) & 0x0FFFU);
                    }
                    break;
                }
                case 0x15U: delay_timer = v[x]; break;
                case 0x18U: sound_timer = v[x]; break;
                case 0x1EU: index_reg = static_cast<uint16_t>((index_reg + v[x]) & 0x0FFFU); break;
                case 0x29U: index_reg = static_cast<uint16_t>(FONT_BASE + (v[x] & 0x0FU) * 5U); break;
                case 0x33U: {
                    uint8_t val = v[x];
                    memory[index_reg & 0x0FFFU] = static_cast<uint8_t>(val / 100U);
                    memory[(index_reg + 1U) & 0x0FFFU] = static_cast<uint8_t>((val / 10U) % 10U);
                    memory[(index_reg + 2U) & 0x0FFFU] = static_cast<uint8_t>(val % 10U);
                    break;
                }
                case 0x55U:
                    for (size_t r = 0U; r <= x; r++) {
                        memory[(index_reg + r) & 0x0FFFU] = v[r];
                    }
                    if (quirks.load_store_increments_i) {
                        index_reg = static_cast<uint16_t>((index_reg + x + 1U) & 0x0FFFU);
                    }
                    break;
                case 0x65U:
                    for (size_t r = 0U; r <= x; r++) {
                        v[r] = memory[(index_reg + r) & 0x0FFFU];
                    }
                    if (quirks.load_store_increments_i) {
                        index_reg = static_cast<uint16_t>((index_reg + x + 1U) & 0x0FFFU);
                    }
                    break;
                default: break;
            }
            break;
        default: break;
    }
}

std::string Chip8::render_ascii() const {
    std::string out;
    out.reserve((DISPLAY_WIDTH + 1U) * DISPLAY_HEIGHT);
    for (size_t y = 0U; y < DISPLAY_HEIGHT; y++) {
        for (size_t x = 0U; x < DISPLAY_WIDTH; x++) {
            out.push_back(display[y * DISPLAY_WIDTH + x] ? '#' : '.');
        }
        out.push_back('\n');
    }
    return out;
}

std::vector<uint8_t> Chip8::serialize_state() const {
    std::vector<uint8_t> buf;
    buf.reserve(6400U);
    buf.insert(buf.end(), {'C', 'H', '8', 'S', 1U});

    auto push_u16 = [&buf](uint16_t val) {
        buf.push_back(static_cast<uint8_t>(val >> 8));
        buf.push_back(static_cast<uint8_t>(val & 0xFFU));
    };
    auto push_u32 = [&buf](uint32_t val) {
        buf.push_back(static_cast<uint8_t>(val >> 24));
        buf.push_back(static_cast<uint8_t>((val >> 16) & 0xFFU));
        buf.push_back(static_cast<uint8_t>((val >> 8) & 0xFFU));
        buf.push_back(static_cast<uint8_t>(val & 0xFFU));
    };

    buf.insert(buf.end(), memory.begin(), memory.end());
    buf.insert(buf.end(), v.begin(), v.end());
    push_u16(index_reg);
    push_u16(pc);
    for (uint16_t s : stack) push_u16(s);
    buf.push_back(sp);
    buf.push_back(delay_timer);
    buf.push_back(sound_timer);
    buf.push_back(static_cast<uint8_t>(quirks.shift_uses_vy));
    buf.push_back(static_cast<uint8_t>(quirks.jump_bnnn_uses_vx));
    buf.push_back(static_cast<uint8_t>(quirks.load_store_increments_i));
    push_u32(rng_state);
    buf.insert(buf.end(), display.begin(), display.end());

    uint32_t csum = fnv1a_32(buf.data(), buf.size());
    push_u32(csum);
    return buf;
}

bool Chip8::deserialize_state(const std::vector<uint8_t>& data) {
    constexpr size_t expected = 5U + MEMORY_SIZE + 16U + 4U + 32U + 6U + 4U + (DISPLAY_WIDTH * DISPLAY_HEIGHT) + 4U;
    if (data.size() != expected) {
        return false;
    }
    if (data[0] != 'C' || data[1] != 'H' || data[2] != '8' || data[3] != 'S' || data[4] != 1U) {
        return false;
    }
    auto read_u32 = [&data](size_t off) -> uint32_t {
        return (static_cast<uint32_t>(data[off]) << 24) |
               (static_cast<uint32_t>(data[off + 1U]) << 16) |
               (static_cast<uint32_t>(data[off + 2U]) << 8) |
               static_cast<uint32_t>(data[off + 3U]);
    };
    uint32_t stored = read_u32(data.size() - 4U);
    if (fnv1a_32(data.data(), data.size() - 4U) != stored) {
        return false;
    }

    size_t pos = 5U + MEMORY_SIZE + 16U;
    auto read_u16 = [&data, &pos]() -> uint16_t {
        uint16_t val = static_cast<uint16_t>((static_cast<uint16_t>(data[pos]) << 8) | data[pos + 1U]);
        pos += 2U;
        return val;
    };

    uint16_t new_index = read_u16();
    uint16_t new_pc = read_u16();
    std::array<uint16_t, 16> new_stack{};
    for (uint16_t& s : new_stack) {
        s = read_u16();
    }
    uint8_t new_sp = data[pos++];
    uint8_t new_dt = data[pos++];
    uint8_t new_st = data[pos++];
    uint8_t q_shift = data[pos++];
    uint8_t q_jump = data[pos++];
    uint8_t q_ls = data[pos++];
    uint32_t new_rng = read_u32(pos);
    pos += 4U;

    if (new_index >= MEMORY_SIZE || new_pc >= MEMORY_SIZE || new_sp > stack.size()) {
        return false;
    }
    for (uint16_t s : new_stack) {
        if (s >= MEMORY_SIZE) {
            return false;
        }
    }
    if (q_shift > 1U || q_jump > 1U || q_ls > 1U) {
        return false;
    }
    for (size_t i = 0U; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) {
        if (data[pos + i] > 1U) {
            return false;
        }
    }

    // All structural & bounds checks succeeded; commit atomically.
    std::copy_n(data.begin() + 5, MEMORY_SIZE, memory.begin());
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(5U + MEMORY_SIZE), 16U, v.begin());
    index_reg = new_index;
    pc = new_pc;
    stack = new_stack;
    sp = new_sp;
    delay_timer = new_dt;
    sound_timer = new_st;
    quirks.shift_uses_vy = (q_shift != 0U);
    quirks.jump_bnnn_uses_vx = (q_jump != 0U);
    quirks.load_store_increments_i = (q_ls != 0U);
    rng_state = new_rng;
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(pos), DISPLAY_WIDTH * DISPLAY_HEIGHT, display.begin());
    halted_for_key = false;
    return true;
}

}  // namespace chip8

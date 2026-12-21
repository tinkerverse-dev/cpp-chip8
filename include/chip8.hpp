#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace chip8 {

inline constexpr size_t MEMORY_SIZE = 4096;
inline constexpr size_t DISPLAY_WIDTH = 64;
inline constexpr size_t DISPLAY_HEIGHT = 32;
inline constexpr uint16_t FONT_BASE = 0x050;
inline constexpr uint16_t ROM_START = 0x200;

struct QuirkMode {
    bool shift_uses_vy{true};
    bool jump_bnnn_uses_vx{false};
    bool load_store_increments_i{true};

    static QuirkMode vip() { return {true, false, true}; }
    static QuirkMode superchip() { return {false, true, false}; }
};

class Chip8 {
public:
    Chip8();

    void reset();
    bool load_rom(const std::vector<uint8_t>& rom, uint16_t start_addr = ROM_START);
    void step();
    void tick_timers();

    uint16_t fetch_opcode() const;
    std::string render_ascii() const;
    std::vector<uint8_t> serialize_state() const;
    bool deserialize_state(const std::vector<uint8_t>& data);

    QuirkMode quirks{QuirkMode::vip()};
    std::array<uint8_t, MEMORY_SIZE> memory{};
    std::array<uint8_t, 16> v{};
    uint16_t index_reg{0};
    uint16_t pc{ROM_START};
    std::array<uint16_t, 16> stack{};
    uint8_t sp{0};
    uint8_t delay_timer{0};
    uint8_t sound_timer{0};
    std::array<uint8_t, 16> keypad{};
    std::array<uint8_t, DISPLAY_WIDTH * DISPLAY_HEIGHT> display{};
    bool halted_for_key{false};
    uint32_t rng_state{0x12345678U};
};

std::string disassemble_opcode(uint16_t opcode);

}  // namespace chip8

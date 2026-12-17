#include "chip8.hpp"

#include <cassert>
#include <iostream>

static void test_arithmetic_bcd_subroutines_and_sprite_collision() {
    chip8::Chip8 vm;
    std::vector<uint8_t> rom = {
        0x60, 0xFE,  // LD V0, 254
        0x61, 0x05,  // LD V1, 5
        0x80, 0x14,  // ADD V0, V1 -> V0=3, VF=1
        0x62, 0x7B,  // LD V2, 123
        0xA3, 0x00,  // LD I, 0x300
        0xF2, 0x33,  // LD B, V2 -> memory[0x300..0x302] = {1,2,3}
        0x22, 0x14,  // CALL 0x214
        0xF5, 0x29,  // LD F, V5 (font 'A' since V5=10)
        0xD4, 0x45,  // DRW V4, V4, 5
        0xD4, 0x45,  // DRW same sprite -> sets VF=1 collision & clears pixels
        // subroutine at 0x214:
        0x65, 0x0A,  // LD V5, 10
        0x00, 0xEE,  // RET
    };
    vm.load_rom(rom);
    for (int i = 0; i < 10; i++) vm.step();
    assert(vm.v[0] == 3U && vm.v[0xF] == 1U);
    assert(vm.memory[0x300] == 1U && vm.memory[0x301] == 2U && vm.memory[0x302] == 3U);

    // Draw once (pixels lit, VF=0) then draw again (VF=1 collision)
    vm.step();
    assert(vm.v[0xF] == 0U && vm.display[0] == 1U);
    vm.step();
    assert(vm.v[0xF] == 1U && vm.display[0] == 0U);
}

static void test_quirks_disassembler_and_snapshots() {
    chip8::Chip8 vip;
    vip.quirks = chip8::QuirkMode::vip();
    vip.load_rom({0x60, 0x00, 0x61, 0x08, 0x80, 0x16});  // SHR V0, V1
    for (int i = 0; i < 3; i++) vip.step();
    assert(vip.v[0] == 4U);  // VIP shifts VY into VX

    chip8::Chip8 schip;
    schip.quirks = chip8::QuirkMode::superchip();
    schip.load_rom({0x60, 0x02, 0x61, 0x08, 0x80, 0x16});
    for (int i = 0; i < 3; i++) schip.step();
    assert(schip.v[0] == 1U);  // SCHIP shifts VX in-place

    assert(chip8::disassemble_opcode(0x00E0) == "CLS");
    assert(chip8::disassemble_opcode(0xD125) == "DRW V1, V2, 5");
    assert(chip8::disassemble_opcode(0xF333) == "LD B, V3");

    auto snap = vip.serialize_state();
    chip8::Chip8 restored;
    assert(restored.deserialize_state(snap));
    assert(restored.v[0] == 4U && restored.pc == vip.pc);

    snap[10] ^= 0x55U;  // corrupt checksum payload
    assert(!restored.deserialize_state(snap));
}

int main() {
    test_arithmetic_bcd_subroutines_and_sprite_collision();
    test_quirks_disassembler_and_snapshots();
    std::cout << "cpp-chip8: 2/2 suites passed\n";
    return 0;
}

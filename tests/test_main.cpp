#include "chip8.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_tests_run = 0;

void require(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "FAIL at line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(cond) require((cond), #cond, __LINE__)

uint32_t fnv1a_test(const uint8_t* data, size_t len) {
    uint32_t h = 2166136261U;
    for (size_t i = 0U; i < len; i++) {
        h ^= data[i];
        h *= 16777619U;
    }
    return h;
}

void write_be32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
    buf[off] = static_cast<uint8_t>(v >> 24);
    buf[off + 1U] = static_cast<uint8_t>((v >> 16) & 0xFFU);
    buf[off + 2U] = static_cast<uint8_t>((v >> 8) & 0xFFU);
    buf[off + 3U] = static_cast<uint8_t>(v & 0xFFU);
}

void test_rom_loading_and_malformed_oversized_rejection() {
    chip8::Chip8 vm;
    CHECK(!vm.load_rom({}));
    CHECK(!vm.load_rom(std::vector<uint8_t>(chip8::MEMORY_SIZE - chip8::ROM_START + 1U, 0x00U)));
    CHECK(!vm.load_rom({0x00, 0xE0}, chip8::MEMORY_SIZE));
    CHECK(!vm.load_rom({0x00, 0xE0, 0x12}, chip8::MEMORY_SIZE - 2U));

    // Exact maximum capacity ROM at 0x200 succeeds.
    std::vector<uint8_t> max_rom(chip8::MEMORY_SIZE - chip8::ROM_START, 0x00U);
    CHECK(vm.load_rom(max_rom));
    CHECK(vm.pc == chip8::ROM_START);

    // Custom start address succeeds.
    CHECK(vm.load_rom({0x60, 0x42}, 0x300));
    CHECK(vm.pc == 0x300);
    vm.step();
    CHECK(vm.v[0] == 0x42U);

    // Failed load_rom must leave live VM state intact (atomic rejection).
    CHECK(!vm.load_rom({}));
    CHECK(!vm.load_rom(std::vector<uint8_t>(chip8::MEMORY_SIZE, 0x00U)));
    CHECK(vm.v[0] == 0x42U && vm.pc == 0x302U);
}

void test_flow_control_and_stack_guards() {
    chip8::Chip8 vm;
    // RET on empty stack must not underflow sp.
    CHECK(vm.load_rom({0x00, 0xEE}));
    vm.step();
    CHECK(vm.sp == 0U && vm.pc == 0x202U);

    // Stack overflow guard: recursive self-call 2200 repeated 20 times caps sp at 16.
    CHECK(vm.load_rom({0x22, 0x00}));
    for (int i = 0; i < 20; i++) {
        vm.step();
    }
    CHECK(vm.sp == 16U);

    // JP, CALL/RET, 3XNN, 4XNN, 5XY0, 9XY0 (plus non-zero low nibble ignored for 5XYn/9XYn).
    CHECK(vm.load_rom({
        0x60, 0x05,  // 0x200: LD V0, 5
        0x61, 0x05,  // 0x202: LD V1, 5
        0x30, 0x05,  // 0x204: SE V0, 5 -> skip 0x206
        0x62, 0xFF,  // 0x206: skipped
        0x40, 0x06,  // 0x208: SNE V0, 6 -> skip 0x20A
        0x62, 0xFE,  // 0x20A: skipped
        0x50, 0x10,  // 0x20C: SE V0, V1 -> skip 0x20E
        0x62, 0xFD,  // 0x20E: skipped
        0x50, 0x11,  // 0x210: invalid 5XY1 -> must NOT skip 0x212
        0x63, 0x11,  // 0x212: LD V3, 0x11 (executed)
        0x90, 0x30,  // 0x214: SNE V0, V3 -> skip 0x216
        0x62, 0xFC,  // 0x216: skipped
        0x22, 0x1C,  // 0x218: CALL 0x21C
        0x12, 0x20,  // 0x21A: JP 0x220
        0x64, 0x77,  // 0x21C: LD V4, 0x77
        0x00, 0xEE,  // 0x21E: RET
        0x65, 0x88,  // 0x220: LD V5, 0x88
    }));
    for (int i = 0; i < 13; i++) {
        vm.step();
    }
    CHECK(vm.v[2] == 0U && vm.v[3] == 0x11U && vm.v[4] == 0x77U && vm.v[5] == 0x88U);
    CHECK(vm.sp == 0U && vm.pc == 0x222U);
}

void test_alu_logic_and_vf_order() {
    chip8::Chip8 vm;
    CHECK(vm.load_rom({
        0x60, 0x0F,  // LD V0, 0x0F
        0x61, 0xF0,  // LD V1, 0xF0
        0x82, 0x00,  // LD V2, V0 -> 0x0F
        0x82, 0x11,  // OR V2, V1 -> 0xFF
        0x82, 0x02,  // AND V2, V0 -> 0x0F
        0x82, 0x13,  // XOR V2, V1 -> 0xFF
        0x70, 0xF5,  // ADD V0, 0xF5 -> wraps to 0x04 without touching VF
        // Test 8XY4 ADD with carry and VF as destination (VF flag must be written LAST!)
        0x6F, 0xFA,  // LD VF, 250
        0x63, 0x10,  // LD V3, 16
        0x8F, 0x34,  // ADD VF, V3 -> sum=266, carry=1 -> VF MUST end as 1 (not 10!)
        // Test 8XY5 SUB borrow and no-borrow
        0x64, 0x05,  // LD V4, 5
        0x65, 0x05,  // LD V5, 5
        0x84, 0x55,  // SUB V4, V5 -> V4=0, VF=1 (no borrow when equal)
        0x66, 0x02,  // LD V6, 2
        0x67, 0x05,  // LD V7, 5
        0x86, 0x75,  // SUB V6, V7 -> V6=253, VF=0 (borrow)
        // Test 8XY7 SUBN with x == VF
        0x6F, 0x03,  // LD VF, 3
        0x68, 0x0A,  // LD V8, 10
        0x8F, 0x87,  // SUBN VF, V8 -> V8 >= VF -> VF MUST end as 1
        // Test CXNN RND mask
        0xC9, 0x0F,  // RND V9, 0x0F -> V9 <= 0x0F
    }));
    for (int i = 0; i < 10; i++) vm.step();
    CHECK(vm.v[2] == 0xFFU && vm.v[0] == 0x04U);
    CHECK(vm.v[0xFU] == 1U);  // 8F34 carry written last

    for (int i = 0; i < 3; i++) vm.step();
    CHECK(vm.v[4] == 0U && vm.v[0xFU] == 1U);

    for (int i = 0; i < 3; i++) vm.step();
    CHECK(vm.v[6] == 253U && vm.v[0xFU] == 0U);

    for (int i = 0; i < 4; i++) vm.step();
    CHECK(vm.v[0xFU] == 1U);  // 8F87 flag written last
    CHECK((vm.v[9] & 0xF0U) == 0U);
}

void test_vip_vs_superchip_quirks() {
    // 1. Shift quirks (8XY6 SHR & 8XYE SHL)
    chip8::Chip8 vip;
    vip.quirks = chip8::QuirkMode::vip();
    CHECK(vip.load_rom({0x60, 0x00, 0x61, 0x83, 0x80, 0x16, 0x82, 0x1E}));
    for (int i = 0; i < 3; i++) vip.step();
    CHECK(vip.v[0] == 0x41U && vip.v[0xFU] == 1U);  // VIP shifts V1 into V0
    vip.step();
    CHECK(vip.v[2] == 0x06U && vip.v[0xFU] == 1U);  // VIP SHL V1 into V2

    chip8::Chip8 schip;
    schip.quirks = chip8::QuirkMode::superchip();
    CHECK(schip.load_rom({0x60, 0x02, 0x61, 0x83, 0x80, 0x16, 0x60, 0x81, 0x80, 0x1E}));
    for (int i = 0; i < 3; i++) schip.step();
    CHECK(schip.v[0] == 0x01U && schip.v[0xFU] == 0U);  // SCHIP shifts V0 in-place
    for (int i = 0; i < 2; i++) schip.step();
    CHECK(schip.v[0] == 0x02U && schip.v[0xFU] == 1U);

    // 2. BNNN Jump quirks (V0+NNN vs VX+NNN)
    CHECK(vip.load_rom({0x60, 0x10, 0x63, 0x20, 0xB3, 0x00}));
    for (int i = 0; i < 3; i++) vip.step();
    CHECK(vip.pc == 0x310U);

    CHECK(schip.load_rom({0x60, 0x10, 0x63, 0x20, 0xB3, 0x00}));
    for (int i = 0; i < 3; i++) schip.step();
    CHECK(schip.pc == 0x320U);

    // 3. FX55 / FX65 I-increment quirks
    CHECK(vip.load_rom({0xA4, 0x00, 0x60, 0xAA, 0x61, 0xBB, 0xF1, 0x55, 0xA4, 0x00, 0xF1, 0x65}));
    for (int i = 0; i < 4; i++) vip.step();
    CHECK(vip.index_reg == 0x402U);
    vip.v[0] = 0; vip.v[1] = 0;
    for (int i = 0; i < 2; i++) vip.step();
    CHECK(vip.v[0] == 0xAAU && vip.v[1] == 0xBBU && vip.index_reg == 0x402U);

    CHECK(schip.load_rom({0xA4, 0x00, 0x60, 0xAA, 0x61, 0xBB, 0xF1, 0x55, 0xF1, 0x65}));
    for (int i = 0; i < 4; i++) schip.step();
    CHECK(schip.index_reg == 0x400U);
    schip.v[0] = 0; schip.v[1] = 0;
    schip.step();
    CHECK(schip.v[0] == 0xAAU && schip.v[1] == 0xBBU && schip.index_reg == 0x400U);
}

void test_index_bcd_and_font_ops() {
    chip8::Chip8 vm;
    CHECK(vm.load_rom({
        0xAF, 0xFE,  // LD I, 0xFFE
        0x60, 0x05,  // LD V0, 5
        0xF0, 0x1E,  // ADD I, V0 -> wraps 12-bit to 0x003
        0x61, 0x0F,  // LD V1, 0x0F ('F')
        0xF1, 0x29,  // LD F, V1 -> FONT_BASE + 15*5
        0xA3, 0x00,  // LD I, 0x300
        0x62, 0xFF,  // LD V2, 255
        0xF2, 0x33,  // LD B, V2 -> {2, 5, 5}
    }));
    for (int i = 0; i < 3; i++) vm.step();
    CHECK(vm.index_reg == 0x003U);
    for (int i = 0; i < 2; i++) vm.step();
    CHECK(vm.index_reg == static_cast<uint16_t>(chip8::FONT_BASE + 75U));
    for (int i = 0; i < 3; i++) vm.step();
    CHECK(vm.memory[0x300] == 2U && vm.memory[0x301] == 5U && vm.memory[0x302] == 5U);
}

void test_timers_and_keypad_opcodes() {
    chip8::Chip8 vm;
    CHECK(vm.load_rom({
        0x60, 0x02,  // LD V0, 2
        0xF0, 0x15,  // LD DT, V0
        0xF0, 0x18,  // LD ST, V0
        0xF1, 0x07,  // LD V1, DT
        0x62, 0x0A,  // LD V2, 0x0A
        0xE2, 0x9E,  // SKP V2 (key A pressed -> skip)
        0x63, 0x99,  // skipped
        0xE2, 0xA1,  // SKNP V2 (key A released -> skip)
        0x63, 0x88,  // skipped
        0xF4, 0x0A,  // LD V4, K (wait for key)
    }));
    for (int i = 0; i < 3; i++) vm.step();
    CHECK(vm.delay_timer == 2U && vm.sound_timer == 2U);
    vm.tick_timers();
    CHECK(vm.delay_timer == 1U && vm.sound_timer == 1U);
    vm.step();
    CHECK(vm.v[1] == 1U);
    vm.tick_timers();
    vm.tick_timers();  // must clamp at 0
    CHECK(vm.delay_timer == 0U && vm.sound_timer == 0U);

    vm.step();  // LD V2, 0x0A
    vm.keypad[0x0A] = 1U;
    vm.step();  // SKP V2 -> skips 0x20C
    vm.keypad[0x0A] = 0U;
    vm.step();  // SKNP V2 -> skips 0x210
    CHECK(vm.v[3] == 0U);

    uint16_t wait_pc = vm.pc;
    vm.step();  // FX0A with no keys pressed -> halted, PC unchanged
    CHECK(vm.halted_for_key && vm.pc == wait_pc);
    vm.keypad[0x07] = 1U;
    vm.step();  // FX0A resumes with key 7
    CHECK(!vm.halted_for_key && vm.v[4] == 7U && vm.pc == wait_pc + 2U);
}

void test_display_cls_wrap_clip_and_collision() {
    chip8::Chip8 vm;
    CHECK(vm.load_rom({
        0xA3, 0x00,  // LD I, 0x300 (will store 0xFF, 0xFF)
        0x60, 0x42,  // LD V0, 66 -> wraps to x=2
        0x61, 0x21,  // LD V1, 33 -> wraps to y=1
        0xD0, 0x10,  // DRW V0, V1, 0 -> 0-height draws nothing, VF=0
        0xD0, 0x11,  // DRW V0, V1, 1 -> draws 8 pixels at (2..9, 1)
        0xD0, 0x11,  // DRW again -> collision VF=1, clears pixels
        0x62, 0x3C,  // LD V2, 60 (near right edge 64)
        0x63, 0x1F,  // LD V3, 31 (bottom row 31)
        0xD2, 0x32,  // DRW V2, V3, 2 -> clips at x=64 and y=32
        0x00, 0xE0,  // CLS
    }));
    vm.memory[0x300] = 0xFFU;
    vm.memory[0x301] = 0xFFU;

    for (int i = 0; i < 4; i++) vm.step();
    CHECK(vm.v[0xFU] == 0U && vm.display[1U * 64U + 2U] == 0U);

    vm.step();  // draw at wrapped (2, 1)
    CHECK(vm.v[0xFU] == 0U && vm.display[1U * 64U + 2U] == 1U && vm.display[1U * 64U + 9U] == 1U);
    CHECK(vm.render_ascii().size() == (chip8::DISPLAY_WIDTH + 1U) * chip8::DISPLAY_HEIGHT);

    vm.step();  // XOR collision clears pixels and sets VF=1
    CHECK(vm.v[0xFU] == 1U && vm.display[1U * 64U + 2U] == 0U);

    for (int i = 0; i < 3; i++) vm.step();
    // Pixels (60..63, 31) lit, but must NOT wrap to (0, 31) or (60, 0).
    CHECK(vm.display[31U * 64U + 60U] == 1U && vm.display[31U * 64U + 63U] == 1U);
    CHECK(vm.display[31U * 64U + 0U] == 0U && vm.display[0U * 64U + 60U] == 0U);

    vm.step();  // CLS clears entire display
    for (uint8_t px : vm.display) {
        CHECK(px == 0U);
    }

    // DXYN with I=0xFFE straddling 4 KiB boundary wraps cleanly into 0x000..0x001.
    CHECK(vm.load_rom({0xAF, 0xFE, 0x60, 0x00, 0x61, 0x00, 0xD0, 0x14}));
    vm.memory[0xFFE] = 0x80U;
    vm.memory[0xFFF] = 0x40U;
    vm.memory[0x000] = 0x20U;
    vm.memory[0x001] = 0x10U;
    for (int i = 0; i < 4; i++) vm.step();
    CHECK(vm.display[0U * 64U + 0U] == 1U && vm.display[1U * 64U + 1U] == 1U);
    CHECK(vm.display[2U * 64U + 2U] == 1U && vm.display[3U * 64U + 3U] == 1U);
}

void test_disassembler_all_35_opcodes() {
    struct Case { uint16_t op; const char* text; };
    const Case cases[] = {
        {0x00E0, "CLS"}, {0x00EE, "RET"}, {0x0123, "SYS 0x123"},
        {0x1234, "JP 0x234"}, {0x2345, "CALL 0x345"},
        {0x31AB, "SE V1, 0xAB"}, {0x42CD, "SNE V2, 0xCD"}, {0x5340, "SE V3, V4"},
        {0x65EF, "LD V5, 0xEF"}, {0x7612, "ADD V6, 0x12"},
        {0x8120, "LD V1, V2"}, {0x8121, "OR V1, V2"}, {0x8122, "AND V1, V2"},
        {0x8123, "XOR V1, V2"}, {0x8124, "ADD V1, V2"}, {0x8125, "SUB V1, V2"},
        {0x8126, "SHR V1, V2"}, {0x8127, "SUBN V1, V2"}, {0x812E, "SHL V1, V2"},
        {0x9780, "SNE V7, V8"}, {0xA9AB, "LD I, 0x9AB"}, {0xB123, "JP V0, 0x123"},
        {0xC4FF, "RND V4, 0xFF"}, {0xD125, "DRW V1, V2, 5"},
        {0xE59E, "SKP V5"}, {0xE6A1, "SKNP V6"},
        {0xF007, "LD V0, DT"}, {0xF10A, "LD V1, K"}, {0xF215, "LD DT, V2"},
        {0xF318, "LD ST, V3"}, {0xF41E, "ADD I, V4"}, {0xF529, "LD F, V5"},
        {0xF633, "LD B, V6"}, {0xF755, "LD [I], V7"}, {0xF865, "LD V8, [I]"},
        // Invalid variants must decode as raw DW words.
        {0x5123, "DW 0x5123"}, {0x9123, "DW 0x9123"}, {0x8129, "DW 0x8129"},
        {0xE100, "DW 0xE100"}, {0xF1FF, "DW 0xF1FF"},
    };
    for (const auto& c : cases) {
        CHECK(chip8::disassemble_opcode(c.op) == c.text);
    }
}

void test_savestate_ch8s_fnv1a_integrity_and_bounds() {
    chip8::Chip8 src;
    src.quirks = chip8::QuirkMode::superchip();
    CHECK(src.load_rom({0x60, 0x42, 0xA3, 0x10, 0xF0, 0x15}));
    for (int i = 0; i < 3; i++) src.step();
    src.display[17] = 1U;

    auto snap = src.serialize_state();
    chip8::Chip8 dst;
    CHECK(dst.deserialize_state(snap));
    CHECK(dst.v[0] == 0x42U && dst.index_reg == 0x310U && dst.delay_timer == 0x42U);
    CHECK(dst.pc == src.pc && dst.display[17] == 1U && !dst.quirks.shift_uses_vy);

    // Payload corruption, checksum corruption, bad magic, bad version, truncation, extra byte.
    auto bad_payload = snap;
    bad_payload[10] ^= 0x55U;
    CHECK(!dst.deserialize_state(bad_payload));

    auto bad_chk = snap;
    bad_chk.back() ^= 0x01U;
    CHECK(!dst.deserialize_state(bad_chk));

    auto bad_magic = snap;
    bad_magic[0] = 'X';
    write_be32(bad_magic, bad_magic.size() - 4U, fnv1a_test(bad_magic.data(), bad_magic.size() - 4U));
    CHECK(!dst.deserialize_state(bad_magic));

    auto bad_ver = snap;
    bad_ver[4] = 2U;
    write_be32(bad_ver, bad_ver.size() - 4U, fnv1a_test(bad_ver.data(), bad_ver.size() - 4U));
    CHECK(!dst.deserialize_state(bad_ver));

    auto trunc = snap;
    trunc.pop_back();
    CHECK(!dst.deserialize_state(trunc));

    auto extra = snap;
    extra.push_back(0U);
    CHECK(!dst.deserialize_state(extra));

    // Valid-checksum snapshot with out-of-range sp (20 > 16) must be rejected without mutating dst.
    auto bad_sp = snap;
    size_t sp_off = 5U + chip8::MEMORY_SIZE + 16U + 4U + 32U;
    bad_sp[sp_off] = 20U;
    write_be32(bad_sp, bad_sp.size() - 4U, fnv1a_test(bad_sp.data(), bad_sp.size() - 4U));
    CHECK(!dst.deserialize_state(bad_sp));

    // Valid-checksum snapshot with out-of-bounds stack return address (>= 4096) must be rejected.
    auto bad_stack = snap;
    size_t stack_off = 5U + chip8::MEMORY_SIZE + 16U + 4U;
    bad_stack[stack_off] = 0xF1U;
    bad_stack[stack_off + 1U] = 0x23U;
    bad_stack[sp_off] = 1U;
    write_be32(bad_stack, bad_stack.size() - 4U, fnv1a_test(bad_stack.data(), bad_stack.size() - 4U));
    CHECK(!dst.deserialize_state(bad_stack));
    CHECK(dst.v[0] == 0x42U && dst.sp == src.sp);
}

#define RUN_TEST(fn)                                       \
    do {                                                   \
        fn();                                              \
        g_tests_run++;                                     \
        std::cout << "  [PASS] " << #fn << "\n";           \
    } while (false)

}  // namespace

int main() {
    RUN_TEST(test_rom_loading_and_malformed_oversized_rejection);
    RUN_TEST(test_flow_control_and_stack_guards);
    RUN_TEST(test_alu_logic_and_vf_order);
    RUN_TEST(test_vip_vs_superchip_quirks);
    RUN_TEST(test_index_bcd_and_font_ops);
    RUN_TEST(test_timers_and_keypad_opcodes);
    RUN_TEST(test_display_cls_wrap_clip_and_collision);
    RUN_TEST(test_disassembler_all_35_opcodes);
    RUN_TEST(test_savestate_ch8s_fnv1a_integrity_and_bounds);
    std::cout << "cpp-chip8: " << g_tests_run << "/" << g_tests_run << " tests passed\n";
    return 0;
}

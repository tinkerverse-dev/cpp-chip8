#include "chip8.hpp"

#include <cstdio>

namespace chip8 {

std::string disassemble_opcode(uint16_t op) {
    char buf[64];
    uint16_t nnn = op & 0x0FFFU;
    uint8_t nn = static_cast<uint8_t>(op & 0x00FFU);
    uint8_t n = static_cast<uint8_t>(op & 0x000FU);
    unsigned x = (op >> 8) & 0x0FU;
    unsigned y = (op >> 4) & 0x0FU;

    switch (op & 0xF000U) {
        case 0x0000U:
            if (op == 0x00E0U) return "CLS";
            if (op == 0x00EEU) return "RET";
            std::snprintf(buf, sizeof(buf), "SYS 0x%03X", nnn);
            return buf;
        case 0x1000U: std::snprintf(buf, sizeof(buf), "JP 0x%03X", nnn); return buf;
        case 0x2000U: std::snprintf(buf, sizeof(buf), "CALL 0x%03X", nnn); return buf;
        case 0x3000U: std::snprintf(buf, sizeof(buf), "SE V%X, 0x%02X", x, nn); return buf;
        case 0x4000U: std::snprintf(buf, sizeof(buf), "SNE V%X, 0x%02X", x, nn); return buf;
        case 0x5000U:
            if (n == 0U) {
                std::snprintf(buf, sizeof(buf), "SE V%X, V%X", x, y);
                return buf;
            }
            break;
        case 0x6000U: std::snprintf(buf, sizeof(buf), "LD V%X, 0x%02X", x, nn); return buf;
        case 0x7000U: std::snprintf(buf, sizeof(buf), "ADD V%X, 0x%02X", x, nn); return buf;
        case 0x8000U:
            switch (n) {
                case 0x0U: std::snprintf(buf, sizeof(buf), "LD V%X, V%X", x, y); return buf;
                case 0x1U: std::snprintf(buf, sizeof(buf), "OR V%X, V%X", x, y); return buf;
                case 0x2U: std::snprintf(buf, sizeof(buf), "AND V%X, V%X", x, y); return buf;
                case 0x3U: std::snprintf(buf, sizeof(buf), "XOR V%X, V%X", x, y); return buf;
                case 0x4U: std::snprintf(buf, sizeof(buf), "ADD V%X, V%X", x, y); return buf;
                case 0x5U: std::snprintf(buf, sizeof(buf), "SUB V%X, V%X", x, y); return buf;
                case 0x6U: std::snprintf(buf, sizeof(buf), "SHR V%X, V%X", x, y); return buf;
                case 0x7U: std::snprintf(buf, sizeof(buf), "SUBN V%X, V%X", x, y); return buf;
                case 0xEU: std::snprintf(buf, sizeof(buf), "SHL V%X, V%X", x, y); return buf;
                default: break;
            }
            break;
        case 0x9000U:
            if (n == 0U) {
                std::snprintf(buf, sizeof(buf), "SNE V%X, V%X", x, y);
                return buf;
            }
            break;
        case 0xA000U: std::snprintf(buf, sizeof(buf), "LD I, 0x%03X", nnn); return buf;
        case 0xB000U: std::snprintf(buf, sizeof(buf), "JP V0, 0x%03X", nnn); return buf;
        case 0xC000U: std::snprintf(buf, sizeof(buf), "RND V%X, 0x%02X", x, nn); return buf;
        case 0xD000U: std::snprintf(buf, sizeof(buf), "DRW V%X, V%X, %u", x, y, n); return buf;
        case 0xE000U:
            if (nn == 0x9EU) { std::snprintf(buf, sizeof(buf), "SKP V%X", x); return buf; }
            if (nn == 0xA1U) { std::snprintf(buf, sizeof(buf), "SKNP V%X", x); return buf; }
            break;
        case 0xF000U:
            switch (nn) {
                case 0x07U: std::snprintf(buf, sizeof(buf), "LD V%X, DT", x); return buf;
                case 0x0AU: std::snprintf(buf, sizeof(buf), "LD V%X, K", x); return buf;
                case 0x15U: std::snprintf(buf, sizeof(buf), "LD DT, V%X", x); return buf;
                case 0x18U: std::snprintf(buf, sizeof(buf), "LD ST, V%X", x); return buf;
                case 0x1EU: std::snprintf(buf, sizeof(buf), "ADD I, V%X", x); return buf;
                case 0x29U: std::snprintf(buf, sizeof(buf), "LD F, V%X", x); return buf;
                case 0x33U: std::snprintf(buf, sizeof(buf), "LD B, V%X", x); return buf;
                case 0x55U: std::snprintf(buf, sizeof(buf), "LD [I], V%X", x); return buf;
                case 0x65U: std::snprintf(buf, sizeof(buf), "LD V%X, [I]", x); return buf;
                default: break;
            }
            break;
        default: break;
    }
    std::snprintf(buf, sizeof(buf), "DW 0x%04X", op);
    return buf;
}

}  // namespace chip8

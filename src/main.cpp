#include "chip8.hpp"

#include <iostream>
#include <vector>

int main() {
    chip8::Chip8 vm;
    std::vector<uint8_t> rom = {
        0x60, 0x0AU,  // LD V0, 10
        0xF0, 0x29,  // LD F, V0 ('A')
        0x61, 0x04,  // LD V1, 4
        0x62, 0x04,  // LD V2, 4
        0xD1, 0x25,  // DRW V1, V2, 5
        0x12, 0x0A,  // loop
    };
    vm.load_rom(rom);
    for (int i = 0; i < 6; i++) {
        vm.step();
    }
    std::cout << vm.render_ascii();
    return 0;
}

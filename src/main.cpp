#include "chip8.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    chip8::Chip8 vm;
    std::vector<uint8_t> rom;
    int cycles = 6;

    if (argc == 1) {
        rom = {
            0x60, 0x0AU,  // LD V0, 10
            0xF0, 0x29,  // LD F, V0 ('A')
            0x61, 0x04,  // LD V1, 4
            0x62, 0x04,  // LD V2, 4
            0xD1, 0x25,  // DRW V1, V2, 5
            0x12, 0x0A,  // loop
        };
    } else if (argc == 2) {
        std::string arg = argv[1];
        if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: chip8_vm [rom.ch8]\n";
            return 0;
        }
        if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << "\n";
            return 1;
        }
        std::ifstream in(arg, std::ios::binary);
        if (!in) {
            std::cerr << "Failed to open ROM file: " << arg << "\n";
            return 1;
        }
        rom.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        cycles = 64;
    } else {
        std::cerr << "Usage: chip8_vm [rom.ch8]\n";
        return 1;
    }

    if (!vm.load_rom(rom)) {
        std::cerr << "Invalid or oversized ROM (" << rom.size() << " bytes)\n";
        return 1;
    }
    for (int i = 0; i < cycles; i++) {
        vm.step();
    }
    std::cout << vm.render_ascii();
    return 0;
}

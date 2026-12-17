# cpp-chip8

A complete CHIP-8 virtual machine and disassembler written in pure C++20 STL. It emulates 4 KiB RAM, registers `V0` through `VF`, the `I` index register, 16-level call stack, 60 Hz delay and sound timers, all 35 standard opcodes, VIP vs SUPER-CHIP quirk toggles, deterministic checksummed binary snapshots, and ASCII terminal framebuffer output.

## Features

- All 35 CHIP-8 opcodes (`00E0`..`FX65`)
- Configurable quirk toggles (`shift_uses_vy`, `jump_bnnn_uses_vx`, `load_store_increments_i`)
- Built-in 4x5 hexadecimal fontset (`0x050..0x09F`)
- Full opcode disassembler (`disassemble_opcode`)
- Binary state snapshots (`CH8S`) protected with FNV-1a integrity verification
- ASCII framebuffer renderer for terminal and headless testing

## Build and Test

```sh
make all
./build/chip8_vm
make test
make sanitize
```

## License

MIT

# cpp-chip8

[![CI](https://github.com/tinkerverse-dev/cpp-chip8/actions/workflows/ci.yml/badge.svg)](https://github.com/tinkerverse-dev/cpp-chip8/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A CHIP-8 virtual machine, disassembler, and state-snapshot library written in pure C++20 STL. It emulates 4 KiB RAM, registers `V0` through `VF`, the `I` index register, 16-level call stack, 60 Hz delay and sound timers, all 35 standard opcodes, configurable VIP vs SUPER-CHIP quirk toggles, FNV-1a checksummed binary snapshots (`CH8S`), and ASCII framebuffer rendering.

## Architecture & Memory Map

```text
  Memory Map (4096 bytes)                CPU Fetch-Decode-Execute
  +--------------------------+ 0x000     +----------------------+
  | Reserved / Interpreter   |           | PC -> fetch 16-bit   |
  | 0x050..0x09F: 4x5 Font   |           | big-endian opcode    |
  +--------------------------+ 0x200     +----------+-----------+
  | Program ROM & Work RAM   |                      |
  | (up to 3584 bytes)       |                      v
  +--------------------------+ 0xFFF     +----------------------+
                                         | ALU / Branch / Stack |
  Peripherals                            | V0..VF (flag last)   |
  - 64x32 monochrome XOR display         | I, SP (0..16), DT/ST |
  - 16-key hex keypad (0x0..0xF)         +----------+-----------+
  - CH8S snapshot + FNV-1a checksum                 |
                                                    v
                                         render_ascii() / serialize_state()
```

## Module Layout

- `include/chip8.hpp`: `Chip8` VM state, `QuirkMode` presets (`vip()` / `superchip()`), and disassembler API
- `src/cpu.cpp`: ROM validation, 35-opcode execution core, timer ticks, ASCII display renderer, and validated `CH8S` FNV-1a snapshot codec
- `src/disasm.cpp`: complete 35-opcode disassembler with `DW 0xXXXX` fallback for undefined words
- `src/main.cpp`: CLI runner executing the built-in font demo or a `.ch8` ROM file
- `tests/test_main.cpp`: 9 unit tests covering all 35 opcodes, `VF` write ordering, stack guards, VIP/SUPER-CHIP quirks, sprite wrap/clip, disassembler, and snapshot corruption/bounds rejection

## Build, Run, and Test

```sh
make all
./build/chip8_vm
./build/chip8_vm path/to/rom.ch8
make test
make sanitize
```

Sample output (built-in demo rendering glyph `A` at `(4, 4)`):

```text
....####........................................................
....#..#........................................................
....####........................................................
....#..#........................................................
....#..#........................................................
```

## Design Trade-offs

- **Headless ASCII framebuffer instead of SDL/audio**: keeping the emulator pure C++20 STL enables deterministic cycle-by-cycle testing and ASan/UBSan checks in headless CI without graphics or audio drivers; `sound_timer` tracks beep duration without opening a host audio device.
- **Explicit quirk flags**: COSMAC VIP and SUPER-CHIP ROMs disagree on `8XY6`/`8XYE`, `BNNN`, and `FX55`/`FX65`; exposing `QuirkMode` avoids hardcoding one dialect.
- **Atomic snapshot validation**: `deserialize_state` checks length, header magic/version, FNV-1a checksum, and register/stack/pixel bounds before mutating VM state.

## License

MIT

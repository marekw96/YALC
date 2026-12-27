# YALC Documentation

LED controller for WS2812 strips on Raspberry Pi Pico W and Linux. Runs C++ and embedded MicroPython animations.

## Links

- [Web Config (USB CDC)](../)
- [Source Repository](https://github.com/marekw96/YALC)

## Guides

- [Animations](animations.md): MicroPython animation API, runtime limits, and reference scripts.
- [MCP Simulation Server](mcp.md): headless animation simulator setup, tools, and socket protocol.

## Build Targets

Run `./build.sh --target NAME` from the repository root:

- `raspberry_pico_w` (default): outputs `build/RpiPicoW_YALC.uf2`.
- `linux`: builds the SFML simulator.
- `mcp`: builds `build/animationServer` for headless simulation.

# YALC - Yet Another Led Controller

LED controller for WS2812 strips on Raspberry Pi Pico W and Linux. Runs C++ and embedded MicroPython animations.

- Repository: [github.com/marekw96/YALC](https://github.com/marekw96/YALC)
- Web Config: [marekw96.github.io/YALC](https://marekw96.github.io/YALC/)
- Docs: [marekw96.github.io/YALC/docs](https://marekw96.github.io/YALC/docs/)

## Architecture

```mermaid
graph TD
    A[Python scripts .py] -->|convertToHpp.py| B[C++ headers .py.hpp]
    C[embed.mk & mpconfigport.h] --> D[MicroPython Embed]
    D --> E[micropython_embed]
    B --> F[YALC Animation Engine]
    E --> F
    F --> G[RpiPicoW_YALC.elf / .uf2]
```

- `convertToHpp.py`: converts `.py` animations to static C++ headers (`.py.hpp`).
- `micropython_embed`: embeddable MicroPython runtime generated from `embed.mk` and `mpconfigport.h`.
- `modules/leds`: custom C module exposing LED control to MicroPython.

## Requirements

- CMake 3.16+
- Make or Ninja
- Python 3.8+
- ARM GNU Toolchain (`arm-none-eabi-gcc`, `arm-none-eabi-g++`, `libnewlib-arm-none-eabi`) for Pico W
- SFML (`libsfml-dev`) for Linux simulator (optional)

## Build

```bash
git clone --recursive https://github.com/marekw96/YALC.git
cd YALC
./build.sh
```

`./build.sh` options:

- `--target NAME`: `raspberry_pico_w` (default, outputs `build/RpiPicoW_YALC.uf2`), `linux`, or `mcp`.
- `--clean`: remove `build/` before configuring.
- `--jobs N`: set parallel build jobs (default: `nproc`).

Linux simulator build:

```bash
./build.sh --target linux
```

## Docker Build

Build without installing the ARM toolchain on the host:

```bash
docker build -t yalc-builder .
docker run --rm -v "$(pwd):/workspace" yalc-builder ./build.sh
```

## CI/CD

- [build.yml](.github/workflows/build.yml): builds `RpiPicoW_YALC.{uf2,elf,bin}` in Docker on every push and pull request. Retains artifacts for 30 days and publishes GitHub Releases on `YALC2`.
- [deploy-pages.yml](.github/workflows/deploy-pages.yml): validates `web_config/index.html`, builds `docs/` with MkDocs Material (`--strict`), runs on pull requests for validation, and deploys both to GitHub Pages on pushes to `YALC2`.

## Documentation

- [docs/animations.md](docs/animations.md): guide and API reference for MicroPython animation scripts.
- [docs/mcp.md](docs/mcp.md): headless MCP simulation server setup and protocol.

# YALC Agent Guidelines

- Read [docs/animations.md](docs/animations.md) before writing or editing MicroPython animations.
- Read [docs/mcp.md](docs/mcp.md) before using or changing the MCP simulation server.
- Keep animation `.py` files under ~11 KB for Pico W upload. `WebServer` caps the full HTTP request at 12,287 bytes.
- Test animations through the `yalc` MCP server: call `start`, inspect with `get_parameters` / `get_inputs` / `run` / `skip`, iterate with `reload_script`, and finish with `stop`.
- Rebuild `animationServer` with `CC=gcc CXX=g++ ./build.sh --target mcp` after editing `system/mcp/` C++ files.

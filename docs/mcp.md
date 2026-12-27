# YALC MCP Simulation Server

Headless simulation pipeline for testing YALC MicroPython animations over MCP.

## Architecture

```mermaid
flowchart LR
    Agent["MCP Client / Agent"] -->|"stdio (MCP)"| Bridge["system/mcp/yalc_mcp.py"]
    Bridge -->|"AF_UNIX SOCK_STREAM (JSON lines)"| Server["build/animationServer"]
    Server --> Engine["AnimationEngine (MicroPython)"]
    Engine --> Display["MemoryDisplay"]
```

- `build/animationServer`: runs one animation in MicroPython and renders frames into `MemoryDisplay`.
- `system/mcp/yalc_mcp.py`: exposes MCP tools over stdio and forwards commands to `animationServer`.
- `system/mcp/UnixSocketServer.{hpp,cpp}`: non-blocking Unix domain socket server with buffered TX.
- `system/mcp/ApplicationContext.hpp`: shared runtime state passed to command handlers.
- `system/mcp/commands/`: `ICommand` interface, `CommandDispatcher`, and per-command handlers.
- `system/mcp/json`: `nlohmann/json` (`v3.12.0`) submodule.

## Requirements

- CMake 3.16+ and Make
- GCC 14+ (or 15.2) for C++23 `<print>` and `libstdc++exp`
- Python 3.8+ with `mcp` installed in a virtual environment
- No SFML dependency

## Build

Build from the repository root:

```bash
CC=gcc CXX=g++ ./build.sh --target mcp --clean
```

- Use `CC=gcc CXX=g++` if `/usr/bin/c++` points to GCC 13 or older.
- Omit `--clean` for incremental rebuilds of the `mcp` target.
- Output binary: `build/animationServer`.

## Run `animationServer`

Start the server before calling MCP tools:

```bash
./build/animationServer pythonAnimations/animations/FallingStarColor.py --length 30 --socket /tmp/yalc_mcp.sock
```

Arguments:

- `<animation.py>`: required path to a non-empty regular file.
- `--length N`: LED count (default: `100`).
- `--socket PATH`: Unix socket path (default: `/tmp/yalc_mcp.sock`).
- `--idle-timeout SECONDS`: exit after `SECONDS` without incoming MCP messages (`0` disables timeout, default: `600`).

The server validates the animation file before binding the socket.

## Run `yalc_mcp.py`

Create a virtual environment and install `mcp` if not present:

```bash
python3 -m venv system/mcp/.venv
source system/mcp/.venv/bin/activate
pip install mcp
```

Run the MCP bridge manually:

```bash
YALC_MCP_SOCKET=/tmp/yalc_mcp.sock system/mcp/.venv/bin/python system/mcp/yalc_mcp.py
```

Environment variables:

- `YALC_MCP_SOCKET`: Unix socket path (default: `/tmp/yalc_mcp.sock`).

Do not print to stdout inside `yalc_mcp.py`. Stdout carries MCP stdio JSON-RPC frames.

## MCP Client Configuration

Example entry for an MCP client configuration:

```json
{
  "mcpServers": {
    "yalc": {
      "command": "/absolute/path/to/YALC/system/mcp/.venv/bin/python",
      "args": ["/absolute/path/to/YALC/system/mcp/yalc_mcp.py"],
      "env": {
        "YALC_MCP_SOCKET": "/tmp/yalc_mcp.sock"
      }
    }
  }
}
```

## MCP Tools

| Tool | Arguments | Action |
|---|---|---|
| `run` | `iterations: int` | Execute `N` simulation steps (`33333` us each) and return all frames. |
| `skip` | `iterations: int` | Execute `N` simulation steps (`33333` us each) and return frame metadata without `leds`. |
| `get_parameters` | none | Return parameter count, names, types, defaults, and current values. |
| `set_parameter` | `name: str`, `value: str` | Set one color parameter using 6 hex digits (`RRGGBB`, no `#` or `0x`). |
| `get_inputs` | none | Return input count, names, and types. |
| `set_input` | `name: str`, `value: bool` | Set one digital input (`true` sends `1`, `false` sends `0`). |
| `reload_script` | none | Re-read the startup `.py` file, reset VM state/pixels/iteration counter, and refresh metadata. |

## Unix Socket Protocol

Transport: `AF_UNIX`, `SOCK_STREAM`, UTF-8 JSON objects terminated with `\n`.

### `run`

Request:

```json
{"command": "run", "iterations": 3}
```

Response (sent after all requested iterations complete):

```json
{
  "status": "ok",
  "command": "run",
  "iterations": 3,
  "frames": [
    {"iteration": 0, "leds": ["0x000000", "0x000000"], "stdout": "", "stderr": ""},
    {"iteration": 1, "leds": ["0x400000", "0x000000"], "stdout": "tick\n", "stderr": ""},
    {"iteration": 2, "leds": ["0xff0000", "0x400000"], "stdout": "", "stderr": ""}
  ]
}
```

### `skip`

Request:

```json
{"command": "skip", "iterations": 3}
```

Response (sent after all requested iterations complete):

```json
{
  "status": "ok",
  "command": "skip",
  "iterations": 3,
  "frames": [
    {"iteration": 0, "stdout": "", "stderr": ""},
    {"iteration": 1, "stdout": "tick\n", "stderr": ""},
    {"iteration": 2, "stdout": "", "stderr": ""}
  ]
}
```

### `get_parameters`

Request:

```json
{"command": "get_parameters"}
```

Response:

```json
{
  "status": "ok",
  "command": "get_parameters",
  "count": 1,
  "parameters": [
    {"name": "color", "type": "color", "default_value": "ffffff", "value": "ffffff"}
  ]
}
```

### `set_parameter`

Request:

```json
{"command": "set_parameter", "name": "color", "value": "00ff00"}
```

Response:

```json
{"status": "ok", "command": "set_parameter", "name": "color", "value": "00ff00"}
```

### `get_inputs`

Request:

```json
{"command": "get_inputs"}
```

Response:

```json
{
  "status": "ok",
  "command": "get_inputs",
  "count": 1,
  "inputs": [
    {"name": "input_1", "type": "digital"}
  ]
}
```

### `set_input`

Request:

```json
{"command": "set_input", "name": "input_1", "value": true}
```

Response:

```json
{"status": "ok", "command": "set_input", "name": "input_1", "value": true}
```

### `reload_script`

Request:

```json
{"command": "reload_script"}
```

Response on success:

```json
{
  "status": "ok",
  "command": "reload_script",
  "module_name": "FallingStarColor",
  "parameter_count": 1,
  "input_count": 0,
  "stdout": "",
  "stderr": ""
}
```

Response on script load failure (active animation is invalidated until a later `reload_script` succeeds):

```json
{
  "status": "error",
  "command": "reload_script",
  "message": "Failed to load animation script",
  "stdout": "",
  "stderr": "Traceback (most recent call last):\n  ..."
}
```

### Errors

Any failed validation returns:

```json
{"status": "error", "message": "Reason"}
```

## Agent Workflow

1. Call `get_parameters` and `get_inputs` to discover the animation interface.
2. Call `set_parameter` or `set_input` to configure state before stepping.
3. Call `run(iterations)` with the smallest frame count needed to verify behavior.
4. Inspect `frames[i].leds` (`0xrrggbb` strings, indexed from pixel `0`).
5. Repeat steps 2–4 to test transitions across multiple states.

## Constraints

- `animationServer` handles one connected socket client at a time.
- Simulation timestep is fixed at `33333` us (~30 FPS) per iteration.
- Iteration counter persists across consecutive `run` and `skip` calls.
- `run`, `skip`, `set_parameter`, `set_input`, and `reload_script` fail while another `run` or `skip` is active.
- Only `color` parameters and `digital` inputs are supported.
- Color parameter values must match exactly 6 hex digits (`RRGGBB`).
- `run` and `skip` store every frame in memory before sending; keep `iterations` reasonable for large strips.
- Call `reload_script` after editing the startup animation `.py` file.
- If `reload_script` fails to compile or instantiate the script, the active animation is invalidated until a subsequent `reload_script` succeeds.
- If the startup `.py` file is missing or empty during `reload_script`, the active animation remains intact.
- Keep animation scripts under ~11 KB for Pico W upload. `WebServer` caps the full HTTP request at 12,287 bytes, including headers and URL-encoded form data. `animationServer` does not enforce this limit.

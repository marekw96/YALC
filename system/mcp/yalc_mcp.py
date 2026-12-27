#!/usr/bin/env python3
import json
import os
import socket

from mcp.server.mcpserver import MCPServer

SOCKET_PATH = os.environ.get("YALC_MCP_SOCKET", "/tmp/yalc_mcp.sock")

mcp = MCPServer(
    "yalc-mcp",
    instructions=(
        "Keep animation scripts under ~11 KB for Pico W upload. "
        "WebServer caps the full HTTP request at 12,287 bytes, "
        "including headers and URL-encoded form data."
    ),
)


def send_json(socket_path: str, payload: dict) -> dict:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.connect(socket_path)
        sock.sendall((json.dumps(payload) + "\n").encode("utf-8"))

        buffer = bytearray()
        while True:
            chunk = sock.recv(65536)
            if not chunk:
                break
            buffer.extend(chunk)
            newline_pos = buffer.find(b"\n")
            if newline_pos != -1:
                return json.loads(buffer[:newline_pos].decode("utf-8"))

        if not buffer:
            raise ConnectionError("Server closed connection without a response")
        return json.loads(buffer.decode("utf-8"))


@mcp.tool()
def run(iterations: int) -> dict:
    """Run the animation loop for N iterations and return all recorded LED frames."""
    if iterations <= 0:
        raise ValueError("iterations must be greater than 0")

    payload = {
        "command": "run",
        "iterations": iterations,
    }
    return send_json(SOCKET_PATH, payload)


@mcp.tool()
def skip(iterations: int) -> dict:
    """Run the animation loop for N iterations and return frame metadata without LEDs."""
    if iterations <= 0:
        raise ValueError("iterations must be greater than 0")

    payload = {
        "command": "skip",
        "iterations": iterations,
    }
    return send_json(SOCKET_PATH, payload)


@mcp.tool()
def get_parameters() -> dict:
    """Return the animation parameter count and list of parameter descriptions."""
    return send_json(SOCKET_PATH, {"command": "get_parameters"})


@mcp.tool()
def set_parameter(name: str, value: str) -> dict:
    """Set a single animation color parameter (value as 6 hex digits RRGGBB)."""
    return send_json(SOCKET_PATH, {
        "command": "set_parameter",
        "name": name,
        "value": value,
    })


@mcp.tool()
def get_inputs() -> dict:
    """Return the animation input count and list of input descriptions."""
    return send_json(SOCKET_PATH, {"command": "get_inputs"})


@mcp.tool()
def set_input(name: str, value: bool) -> dict:
    """Set a single digital animation input (on/off)."""
    return send_json(SOCKET_PATH, {
        "command": "set_input",
        "name": name,
        "value": value,
    })


@mcp.tool()
def reload_script() -> dict:
    """Reload the startup animation script from disk and reset simulation state."""
    return send_json(SOCKET_PATH, {"command": "reload_script"})


if __name__ == "__main__":
    mcp.run()

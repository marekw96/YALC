#!/usr/bin/env python3
import atexit
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
from typing import BinaryIO

from mcp.server.mcpserver import MCPServer

DEFAULT_SOCKET_PATH = os.environ.get("YALC_MCP_SOCKET", "/tmp/yalc_mcp.sock")
REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SERVER_BINARY = os.environ.get(
    "YALC_ANIMATION_SERVER",
    str(REPO_ROOT / "build" / "animationServer"),
)
STARTUP_TIMEOUT_SEC = 5.0
STARTUP_POLL_INTERVAL_SEC = 0.05
SHUTDOWN_TIMEOUT_SEC = 2.0
STDERR_TAIL_BYTES = 4096

_managed_process: subprocess.Popen[bytes] | None = None
_managed_stderr: BinaryIO | None = None
_active_socket_path: str = DEFAULT_SOCKET_PATH

mcp = MCPServer(
    "yalc-mcp",
    instructions=(
        "Use start() before simulation tools and stop() when done. "
        "Keep animation scripts under ~11 KB for Pico W upload. "
        "WebServer caps the full HTTP request at 12,287 bytes, "
        "including headers and URL-encoded form data."
    ),
)


def _close_stderr(stderr_file: BinaryIO | None) -> None:
    if stderr_file is not None:
        try:
            stderr_file.close()
        except OSError:
            pass


def _read_stderr_tail(stderr_file: BinaryIO | None) -> str:
    if stderr_file is None:
        return ""
    try:
        stderr_file.flush()
        stderr_file.seek(0, os.SEEK_END)
        size = stderr_file.tell()
        stderr_file.seek(max(0, size - STDERR_TAIL_BYTES), os.SEEK_SET)
        return stderr_file.read().decode("utf-8", errors="replace").strip()
    except OSError:
        return ""


def _clear_managed_state() -> None:
    global _managed_process, _managed_stderr, _active_socket_path
    _close_stderr(_managed_stderr)
    _managed_stderr = None
    _managed_process = None
    _active_socket_path = DEFAULT_SOCKET_PATH


def _reap_if_exited() -> None:
    if _managed_process is not None and _managed_process.poll() is not None:
        _clear_managed_state()


def _current_socket_path() -> str:
    _reap_if_exited()
    return _active_socket_path


def _is_socket_accepting(socket_path: str) -> bool:
    if not os.path.exists(socket_path):
        return False
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
            sock.settimeout(0.2)
            sock.connect(socket_path)
            return True
    except OSError:
        return False


def send_json(socket_path: str, payload: dict, timeout: float | None = None) -> dict:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        if timeout is not None:
            sock.settimeout(timeout)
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


def _terminate_process(proc: subprocess.Popen[bytes]) -> tuple[str, int]:
    try:
        proc.terminate()
        return "terminate", proc.wait(timeout=SHUTDOWN_TIMEOUT_SEC)
    except subprocess.TimeoutExpired:
        proc.kill()
        return "kill", proc.wait(timeout=SHUTDOWN_TIMEOUT_SEC)


def _stop_process(send_quit_command: bool = True) -> dict:
    _reap_if_exited()
    proc = _managed_process
    target_socket = _active_socket_path
    quit_sent = False

    if send_quit_command and os.path.exists(target_socket):
        try:
            reply = send_json(
                target_socket,
                {"command": "quit"},
                timeout=SHUTDOWN_TIMEOUT_SEC,
            )
            quit_sent = reply.get("status") == "ok"
        except OSError:
            pass
        except (ValueError, ConnectionError):
            pass

    if proc is None:
        if quit_sent:
            return {
                "status": "ok",
                "command": "stop",
                "method": "quit",
                "socket_path": target_socket,
            }
        return {
            "status": "ok",
            "command": "stop",
            "already_stopped": True,
            "socket_path": target_socket,
        }

    method = "quit"
    try:
        exit_code = proc.wait(timeout=SHUTDOWN_TIMEOUT_SEC)
    except subprocess.TimeoutExpired:
        method, exit_code = _terminate_process(proc)

    _clear_managed_state()
    return {
        "status": "ok",
        "command": "stop",
        "method": method,
        "exit_code": exit_code,
        "socket_path": target_socket,
    }


def _cleanup_on_exit() -> None:
    _reap_if_exited()
    if _managed_process is not None:
        try:
            _stop_process(send_quit_command=True)
        except Exception:
            pass


atexit.register(_cleanup_on_exit)


@mcp.tool()
def start(
    animation_file: str,
    length: int = 100,
    idle_timeout: int = 600,
    socket_path: str | None = None,
) -> dict:
    """Start animationServer for an animation file and wait until its socket is ready."""
    global _managed_process, _managed_stderr, _active_socket_path

    if not animation_file or not animation_file.strip():
        raise ValueError("animation_file must not be empty")
    if length <= 0:
        raise ValueError("length must be greater than 0")
    if idle_timeout < 0:
        raise ValueError("idle_timeout must be greater than or equal to 0")

    target_socket = DEFAULT_SOCKET_PATH if socket_path is None else socket_path
    if not target_socket or not target_socket.strip():
        raise ValueError("socket_path must not be empty")

    _reap_if_exited()
    if _managed_process is not None:
        return {
            "status": "error",
            "command": "start",
            "message": "animationServer is already running; call stop first",
            "pid": _managed_process.pid,
            "socket_path": _active_socket_path,
        }

    if _is_socket_accepting(target_socket):
        return {
            "status": "error",
            "command": "start",
            "message": f"An animationServer is already listening on {target_socket}; call stop first",
            "socket_path": target_socket,
        }

    server_binary = DEFAULT_SERVER_BINARY
    if not (os.path.isfile(server_binary) and os.access(server_binary, os.X_OK)):
        return {
            "status": "error",
            "command": "start",
            "message": (
                f"animationServer binary not found or not executable: {server_binary}. "
                "Build it with: ./build.sh --target mcp"
            ),
        }

    stderr_file = tempfile.TemporaryFile(mode="w+b")
    cmd = [
        server_binary,
        animation_file,
        "--length",
        str(length),
        "--socket",
        target_socket,
        "--idle-timeout",
        str(idle_timeout),
    ]

    try:
        # Redirect stdout to DEVNULL because MCP stdio uses stdout for JSON-RPC frames.
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.DEVNULL,
            stderr=stderr_file,
        )
    except OSError as exc:
        _close_stderr(stderr_file)
        return {
            "status": "error",
            "command": "start",
            "message": f"Failed to launch animationServer: {exc}",
        }

    deadline = time.monotonic() + STARTUP_TIMEOUT_SEC
    while time.monotonic() < deadline:
        exit_code = proc.poll()
        if exit_code is not None:
            stderr_tail = _read_stderr_tail(stderr_file)
            _close_stderr(stderr_file)
            return {
                "status": "error",
                "command": "start",
                "message": "animationServer exited during startup",
                "exit_code": exit_code,
                "stderr": stderr_tail,
            }
        if _is_socket_accepting(target_socket) and proc.poll() is None:
            _managed_process = proc
            _managed_stderr = stderr_file
            _active_socket_path = target_socket
            return {
                "status": "ok",
                "command": "start",
                "pid": proc.pid,
                "socket_path": target_socket,
                "animation_file": animation_file,
                "length": length,
                "idle_timeout": idle_timeout,
            }
        time.sleep(STARTUP_POLL_INTERVAL_SEC)

    _, exit_code = _terminate_process(proc)
    stderr_tail = _read_stderr_tail(stderr_file)
    _close_stderr(stderr_file)
    return {
        "status": "error",
        "command": "start",
        "message": f"Timed out waiting for animationServer socket: {target_socket}",
        "exit_code": exit_code,
        "stderr": stderr_tail,
    }


@mcp.tool()
def stop() -> dict:
    """Stop the running animationServer via quit command, falling back to termination signals."""
    return _stop_process(send_quit_command=True)


@mcp.tool()
def run(iterations: int) -> dict:
    """Run the animation loop for N iterations and return all recorded LED frames."""
    if iterations <= 0:
        raise ValueError("iterations must be greater than 0")

    payload = {
        "command": "run",
        "iterations": iterations,
    }
    return send_json(_current_socket_path(), payload)


@mcp.tool()
def skip(iterations: int) -> dict:
    """Run the animation loop for N iterations and return frame metadata without LEDs."""
    if iterations <= 0:
        raise ValueError("iterations must be greater than 0")

    payload = {
        "command": "skip",
        "iterations": iterations,
    }
    return send_json(_current_socket_path(), payload)


@mcp.tool()
def get_parameters() -> dict:
    """Return the animation parameter count and list of parameter descriptions."""
    return send_json(_current_socket_path(), {"command": "get_parameters"})


@mcp.tool()
def set_parameter(name: str, value: str) -> dict:
    """Set a single animation color parameter (value as 6 hex digits RRGGBB)."""
    return send_json(_current_socket_path(), {
        "command": "set_parameter",
        "name": name,
        "value": value,
    })


@mcp.tool()
def get_inputs() -> dict:
    """Return the animation input count and list of input descriptions."""
    return send_json(_current_socket_path(), {"command": "get_inputs"})


@mcp.tool()
def set_input(name: str, value: bool) -> dict:
    """Set a single digital animation input (on/off)."""
    return send_json(_current_socket_path(), {
        "command": "set_input",
        "name": name,
        "value": value,
    })


@mcp.tool()
def reload_script() -> dict:
    """Reload the startup animation script from disk and reset simulation state."""
    return send_json(_current_socket_path(), {"command": "reload_script"})


if __name__ == "__main__":
    mcp.run()

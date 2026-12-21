#!/usr/bin/env python3
import argparse
import json
import socket


def send_json(sock: socket.socket, payload: dict) -> str:
    raw = (json.dumps(payload) + "\n").encode("utf-8")
    sock.sendall(raw)

    buffer = bytearray()
    while True:
        chunk = sock.recv(1024)
        if not chunk:
            break
        buffer.extend(chunk)
        newline_pos = buffer.find(b"\n")
        if newline_pos != -1:
            return buffer[:newline_pos].decode("utf-8")
    return buffer.decode("utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Send sample JSON data over a Unix socket.")
    parser.add_argument("--socket", default="/tmp/yalc_mcp.sock", help="Path to the Unix socket.")
    args = parser.parse_args()

    payload = {
        "command": "set_frame",
        "length": 4,
        "leds": [
            {"r": 255, "g": 0, "b": 0},
            {"r": 0, "g": 255, "b": 0},
            {"r": 0, "g": 0, "b": 255},
            {"r": 255, "g": 255, "b": 255},
        ],
    }

    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.connect(args.socket)
        print(f"Sending: {json.dumps(payload)}")
        response = send_json(sock, payload)
        print(f"Response: {response}")


if __name__ == "__main__":
    main()

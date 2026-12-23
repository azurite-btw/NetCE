#!/usr/bin/env python3
"""Saves the calculator's screen as a PNG each time VARS is pressed in NetCE. For debugging.

Run it next to web_helper.py, whose bridge it uses. The pictures go to screenshots/ in the project's folder.
"""
import argparse
import socket
import sys
import time
from pathlib import Path

from PIL import Image

FOLDER = Path(__file__).resolve().parent.parent / "screenshots"
PORT = 8085  # As in web.c.
PIECE = 512  # NetCE waits for an answer after each of these.
SIZE = 320, 240


def pieces(connection):
    while True:
        piece = b""
        while len(piece) < PIECE:
            data = connection.recv(PIECE - len(piece))
            if not data:
                raise ConnectionError("NetCE hung up")
            piece += data
        yield piece
        connection.sendall(b"+")


def receive(connection):
    """Returns the picture. The first piece is the palette. web.c explains the pixels."""
    source = pieces(connection)
    colors, first = [], next(source)
    for i in range(0, PIECE, 2):
        value = int.from_bytes(first[i:i + 2], "little")
        colors += ((value >> 10 & 31) * 255 // 31, ((value >> 5 & 31) << 1 | value >> 15) * 255 // 63, (value & 31) * 255 // 31)
    pixels, count = bytearray(), 0
    while len(pixels) < SIZE[0] * SIZE[1]:
        for byte in next(source):
            if not count and byte >= 0xC0:
                count = byte - 0xC0
            else:
                pixels += bytes([byte]) * (count or 1)
                count = 0
    connection.sendall(b"+")
    picture = Image.frombytes("P", SIZE, bytes(pixels[:SIZE[0] * SIZE[1]]))
    picture.putpalette(colors)
    return picture.convert("RGB")


def serve(server, client, folder):
    while True:
        connection, address = server.accept()
        with connection:
            if address[0] != client:  # Nobody else on the network may use this.
                continue
            connection.settimeout(30)
            start = time.monotonic()
            try:
                picture = receive(connection)
            except OSError as error:
                print(f"The screenshot did not arrive completely: {error}", flush=True)
                continue
        folder.mkdir(exist_ok=True)
        path = folder / f"{time.strftime('%Y-%m-%d %H.%M.%S')}.png"
        picture.save(path)
        print(f"{path} ({time.monotonic() - start:.1f} s)", flush=True)


def main():
    parser = argparse.ArgumentParser(description="Saves NetCE's screen each time VARS is pressed on the calculator.")
    parser.add_argument("--host-ip", default="10.84.0.1", help="this computer's address on the bridge")
    parser.add_argument("--client-ip", default="10.84.0.10", help="the calculator's address")
    args = parser.parse_args()
    with socket.socket() as server:
        server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        if sys.platform == "linux":  # Allows starting before the bridge, which creates the address.
            server.setsockopt(socket.IPPROTO_IP, getattr(socket, "IP_FREEBIND", 15), 1)
        try:
            server.bind((args.host_ip, PORT))
        except OSError as error:
            sys.exit(f"Could not use {args.host_ip}:{PORT}: {error.strerror}")
        server.listen()
        print("Press VARS in NetCE after a page has loaded. Ctrl+C stops this.", flush=True)
        try:
            serve(server, args.client_ip, FOLDER)
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()

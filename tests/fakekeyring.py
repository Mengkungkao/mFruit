#!/usr/bin/env python3
"""A stand-in for gnome-keyring's control socket, for the tests: one that has
saved passwords and a password that opens them, and does with both what the
real one does (daemon/control/gkd-control-server.c).

    python3 fakekeyring.py <socket> <state>

<state> is a file with that password; an empty one means that nothing is saved
yet, so that the next one that asks sets it. Each request is a line of JSON in
<state>.asked: what was asked for, and what the answer was. It runs as the
person whose passwords they are.
"""
import json
import os
import socket
import struct
import sys
from pathlib import Path

DONE, DENIED = 0, 1
NAMES = {1: "open", 2: "change"}


def read(connection, length):
    data = b""
    while len(data) < length:
        more = connection.recv(length - len(data))
        if not more:
            raise EOFError
        data += more
    return data


def words(packet):
    found = []
    while packet:
        length, = struct.unpack(">I", packet[:4])
        found.append(packet[4:4 + length].decode())
        packet = packet[4 + length:]
    return found


def main():
    path, state = sys.argv[1], Path(sys.argv[2])
    server = socket.socket(socket.AF_UNIX)
    server.bind(path)
    server.listen()
    while True:
        connection, _ = server.accept()
        with connection:
            try:
                assert read(connection, 1) == b"\0"
                length, operation = struct.unpack(">II", read(connection, 8))
                asked = words(read(connection, length - 8))
            except EOFError:
                continue
            opens = state.read_text()
            answer = DONE if opens in ("", asked[0]) else DENIED
            if answer == DONE:
                state.write_text(asked[-1])
            with open(f"{state}.asked", "a") as log:
                log.write(json.dumps([NAMES[operation], "done" if answer == DONE else "denied"]) + "\n")
            connection.sendall(struct.pack(">II", 8, answer))


if __name__ == "__main__":
    os.umask(0o077)
    main()

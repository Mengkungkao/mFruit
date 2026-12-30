"""One screen's own picture, for the session tests.

grim asks for a part of the desktop, and puts every screen that shows it into
one picture. With two screens at one place (Duplicate) that says nothing about
either. This asks the compositor for one screen's frame, with
wlr-screencopy-unstable-v1, as a small Wayland client: the few messages it
takes are written here by hand, so nothing more has to be installed.
"""

import array
import mmap
import os
import select
import socket
import struct
import time
import zlib

# wl_shm's names for the pixels' formats, and where red, green and blue are.
FORMATS = {0: (2, 1, 0), 1: (2, 1, 0), 0x34324241: (0, 1, 2), 0x34324258: (0, 1, 2)}
DISPLAY = 1


class Client:
    """A connection to the compositor at a socket."""

    def __init__(self, path, seconds=10):
        self.socket = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.socket.connect(str(path))
        self.deadline = time.monotonic() + seconds
        self.last = DISPLAY
        self.data = b""
        # What each object said: (opcode, body).
        self.said = {}

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.socket.close()

    def new(self):
        self.last += 1
        self.said[self.last] = []
        return self.last

    def ask(self, thing, opcode, *arguments, fd=None):
        body = b""
        for argument in arguments:
            if isinstance(argument, str):
                text = argument.encode() + b"\0"
                body += struct.pack("=I", len(text)) + text + b"\0" * (-len(text) % 4)
            else:
                body += struct.pack("=I", argument)
        message = struct.pack("=II", thing, (8 + len(body)) << 16 | opcode) + body
        rights = [] if fd is None else [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", [fd]))]
        self.socket.sendmsg([message], rights)

    def listen(self, until):
        """Until that is true: it is asked after each message."""
        while not until():
            while len(self.data) >= 8:
                thing, head = struct.unpack("=II", self.data[:8])
                if len(self.data) < head >> 16:
                    break
                body, self.data = self.data[8:head >> 16], self.data[head >> 16:]
                if thing == DISPLAY and head & 0xFFFF == 0:
                    raise RuntimeError(f"the compositor says: {string(body, 8)[0]}")
                self.said.setdefault(thing, []).append((head & 0xFFFF, body))
                if until():
                    return
            left = self.deadline - time.monotonic()
            if left <= 0 or not select.select([self.socket], [], [], left)[0]:
                raise TimeoutError("the compositor does not answer")
            more = self.socket.recv(65536)
            if not more:
                raise ConnectionError("the compositor has gone")
            self.data += more

    def answers(self, thing, opcode):
        return [body for code, body in self.said[thing] if code == opcode]

    def everything_said(self):
        callback = self.new()
        self.ask(DISPLAY, 0, callback)
        self.listen(lambda: self.said[callback])


def string(body, at):
    """A string in a message, and where the next argument starts."""
    length = struct.unpack_from("=I", body, at)[0]
    return body[at + 4:at + 3 + length].decode(), at + 4 + length + -length % 4


def one_screen(path, name):
    """What the screen on this plug shows, in its own pixels: width, height
    and rows of (red, green, blue). path is the compositor's socket."""
    with Client(path) as client:
        registry = client.new()
        client.ask(DISPLAY, 1, registry)
        client.everything_said()

        def bind(number, interface, version):
            thing = client.new()
            client.ask(registry, 0, number, interface, version, thing)
            return thing

        shm = copier = None
        outputs = []
        for body in client.answers(registry, 0):
            number = struct.unpack_from("=I", body)[0]
            interface, after = string(body, 4)
            version = struct.unpack_from("=I", body, after)[0]
            if interface == "wl_shm":
                shm = bind(number, interface, 1)
            elif interface == "zwlr_screencopy_manager_v1":
                copier = bind(number, interface, min(version, 3))
            elif interface == "wl_output":
                assert version >= 4, "the compositor does not name its screens"
                outputs.append(bind(number, interface, 4))
        assert shm and copier, "the compositor does not let its screens be copied"
        client.everything_said()
        names = {string(client.answers(output, 4)[-1], 0)[0]: output for output in outputs}
        assert name in names, f"no {name} among {sorted(names)}"

        frame = client.new()
        client.ask(copier, 0, frame, 0, names[name])
        # It says what the buffer has to be like, then that this was all.
        client.listen(lambda: client.answers(frame, 6) or client.answers(frame, 3))
        assert not client.answers(frame, 3), f"{name} cannot be copied"
        form, width, height, stride = struct.unpack("=4I", client.answers(frame, 0)[0])
        assert form in FORMATS, hex(form)
        memory = os.memfd_create("one-screen")
        try:
            os.ftruncate(memory, stride * height)
            pool, buffer = client.new(), client.new()
            client.ask(shm, 0, pool, stride * height, fd=memory)
            client.ask(pool, 0, buffer, 0, width, height, stride, form)
            client.ask(frame, 0, buffer)
            client.listen(lambda: client.answers(frame, 2) or client.answers(frame, 3))
            assert not client.answers(frame, 3), f"{name} was not copied"
            with mmap.mmap(memory, stride * height, prot=mmap.PROT_READ) as pixels:
                lines = [pixels[y * stride:y * stride + width * 4] for y in range(height)]
        finally:
            os.close(memory)
        if any(struct.unpack("=I", body)[0] & 1 for body in client.answers(frame, 1)):
            lines.reverse()
    return width, height, [list(zip(*(line[channel::4] for channel in FORMATS[form]))) for line in lines]


def write_png(path, picture):
    width, height, rows = picture

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    raw = b"".join(b"\0" + bytes(value for pixel in row for value in pixel) for row in rows)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))

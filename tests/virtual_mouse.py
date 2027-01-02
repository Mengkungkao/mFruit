"""A mouse for the tests, for a wlroots compositor (labwc, cage): a virtual
pointer that stays until it is closed, as a real one does.

wlrctl makes a new pointer for each thing it does and takes it away at once.
labwc says all the time that there is a pointer, so its clicks arrive; cage
says so only while there is one, and an app under it hears of wlrctl's after
the click is over.

    with VirtualMouse(runtime / "wayland-0", 1280, 720) as mouse:
        mouse.click(640, 360)
"""

import socket
import struct
import time

LEFT = 0x110  # BTN_LEFT


class VirtualMouse:
    """Speaks the Wayland protocol itself, only as much as it takes: the
    registry, and zwlr_virtual_pointer_v1."""

    def __init__(self, path, width, height):
        self.size = (width, height)
        self.socket = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.socket.settimeout(10)
        self.socket.connect(str(path))
        self.data = b""
        # wl_display is 1; ours are the registry 2, a callback 3, the
        # manager 4 and the pointer 5.
        self._send(1, 1, struct.pack("=I", 2))
        self._send(1, 0, struct.pack("=I", 3))
        name = version = None
        while True:
            sender, opcode, body = self._event()
            if sender == 2 and opcode == 0:
                number, length = struct.unpack_from("=II", body)
                if body[8:8 + length - 1] == b"zwlr_virtual_pointer_manager_v1":
                    name, version = number, struct.unpack_from("=I", body, 8 + (length + 3) // 4 * 4)[0]
            elif sender == 3:
                break
        assert name is not None, "the compositor takes no virtual pointers"
        interface = b"zwlr_virtual_pointer_manager_v1\0"
        assert len(interface) % 4 == 0
        self._send(2, 0, struct.pack("=II", name, len(interface)) + interface + struct.pack("=II", version, 4))
        self._send(4, 0, struct.pack("=II", 0, 5))
        # The app hears that there is a pointer, and asks for it.
        time.sleep(0.5)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        self.socket.close()

    def move(self, x, y):
        self._pointer(1, struct.pack("=IIII", round(x), round(y), *self.size))

    def click(self, x, y):
        self.move(x, y)
        time.sleep(0.05)
        for state in (1, 0):
            self._pointer(2, struct.pack("=II", LEFT, state))
            time.sleep(0.05)

    def press(self, x, y, hold=0.1):
        self.move(x, y)
        time.sleep(0.05)
        self._pointer(2, struct.pack("=II", LEFT, 1))
        self.at = (x, y)
        time.sleep(hold)

    def drag(self, x, y, steps=12):
        """With the button down, to (x, y) in steps, as a hand does."""
        fx, fy = self.at
        for i in range(1, steps + 1):
            self.move(fx + (x - fx) * i / steps, fy + (y - fy) * i / steps)
            time.sleep(0.02)
        self.at = (x, y)

    def release(self):
        self._pointer(2, struct.pack("=II", LEFT, 0))
        time.sleep(0.05)

    def _pointer(self, opcode, arguments):
        self._send(5, opcode, struct.pack("=I", int(time.monotonic() * 1000) & 0xffffffff) + arguments)
        self._send(5, 4)

    def _send(self, target, opcode, arguments=b""):
        self.socket.sendall(struct.pack("=II", target, (8 + len(arguments)) << 16 | opcode) + arguments)

    def _receive(self, size):
        while len(self.data) < size:
            chunk = self.socket.recv(65536)
            assert chunk, "the compositor hung up"
            self.data += chunk
        taken, self.data = self.data[:size], self.data[size:]
        return taken

    def _event(self):
        sender, word = struct.unpack("=II", self._receive(8))
        body = self._receive((word >> 16) - 8)
        if sender == 1 and word & 0xffff == 0:
            raise AssertionError(f"Wayland error: {body[8:]!r}")
        return sender, word & 0xffff, body

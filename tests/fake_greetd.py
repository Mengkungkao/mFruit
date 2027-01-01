"""A stand-in for greetd's socket, for the greeter's tests. It speaks
greetd-ipc(7): 32-bit lengths in this machine's byte order, then JSON. It
knows a few users and their passwords, can say something informative before
asking for the password, as PAM does about an expiring password, and records
every request it gets."""

import json
import socket
import struct
import threading


class FakeGreetd:
    def __init__(self, path, users, notes=None, on_wrong=None):
        self.path = str(path)
        self.users = users            # name -> password
        self.notes = notes or {}      # name -> an info message before the password
        self.on_wrong = on_wrong      # called with each wrong answer
        self.requests = []
        self.server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.server.bind(self.path)
        self.server.listen(4)
        self.thread = threading.Thread(target=self._serve, daemon=True)
        self.thread.start()

    def close(self):
        self.server.close()

    def _serve(self):
        while True:
            try:
                connection, _ = self.server.accept()
            except OSError:
                return
            with connection:
                self._talk(connection)

    @staticmethod
    def _read(connection, size):
        data = b""
        while len(data) < size:
            chunk = connection.recv(size - len(data))
            if not chunk:
                return None
            data += chunk
        return data

    def _talk(self, connection):
        user, step = None, None
        while True:
            header = self._read(connection, 4)
            if header is None:
                return
            payload = self._read(connection, struct.unpack("=I", header)[0])
            if payload is None:
                return
            request = json.loads(payload)
            self.requests.append(request)
            kind = request.get("type")
            if kind == "create_session":
                user = request["username"]
                if user in self.notes:
                    step = "note"
                    reply = {"type": "auth_message", "auth_message_type": "info", "auth_message": self.notes[user]}
                else:
                    step = "password"
                    reply = {"type": "auth_message", "auth_message_type": "secret", "auth_message": "Password: "}
            elif kind == "post_auth_message_response" and step == "note":
                step = "password"
                reply = {"type": "auth_message", "auth_message_type": "secret", "auth_message": "Password: "}
            elif kind == "post_auth_message_response" and step == "password":
                if user in self.users and self.users[user] == request.get("response"):
                    step = "in"
                    reply = {"type": "success"}
                else:
                    step = None
                    if self.on_wrong:
                        self.on_wrong(request.get("response"))
                    reply = {"type": "error", "error_type": "auth_error", "description": "pam_authenticate: AUTH_ERR"}
            elif kind == "start_session" and step == "in":
                reply = {"type": "success"}
            elif kind == "cancel_session":
                user, step = None, None
                reply = {"type": "success"}
            else:
                reply = {"type": "error", "error_type": "error", "description": f"unexpected {kind}"}
            data = json.dumps(reply).encode()
            connection.sendall(struct.pack("=I", len(data)) + data)

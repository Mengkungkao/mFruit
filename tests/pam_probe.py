#!/usr/bin/env python3
"""Runs PAM for one service and user, as greetd does, and prints what each
step returned, as JSON. tests/test_greeter.py runs it as root, in a process of
its own, against the PAM files installed on the system:

  pam_probe.py SERVICE USER STEP...

STEP is authenticate, account or open_session, in the order given. An open
session is closed again at the end. $MFRUITOS_PAM_PASSWORD answers PAM's
questions that hide what is typed; other questions get an empty answer.
"""

import ctypes
import ctypes.util
import json
import os
import sys

PROMPT_ECHO_OFF = 1
ESTABLISH_CRED = 0x2
DELETE_CRED = 0x4


class Message(ctypes.Structure):
    _fields_ = [("msg_style", ctypes.c_int), ("msg", ctypes.c_char_p)]


class Response(ctypes.Structure):
    # resp is a char * that PAM frees: it is made with strdup.
    _fields_ = [("resp", ctypes.c_void_p), ("resp_retcode", ctypes.c_int)]


CONV = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.POINTER(Message)),
                        ctypes.POINTER(ctypes.POINTER(Response)), ctypes.c_void_p)


class Conv(ctypes.Structure):
    _fields_ = [("conv", CONV), ("appdata_ptr", ctypes.c_void_p)]


libc = ctypes.CDLL(ctypes.util.find_library("c"))
libc.calloc.restype = ctypes.c_void_p
libc.calloc.argtypes = [ctypes.c_size_t, ctypes.c_size_t]
libc.strdup.restype = ctypes.c_void_p
libc.strdup.argtypes = [ctypes.c_char_p]

pam = ctypes.CDLL(ctypes.util.find_library("pam"))
pam.pam_start.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.POINTER(Conv), ctypes.POINTER(ctypes.c_void_p)]
pam.pam_strerror.restype = ctypes.c_char_p
pam.pam_strerror.argtypes = [ctypes.c_void_p, ctypes.c_int]
for name in ("pam_authenticate", "pam_acct_mgmt", "pam_setcred", "pam_open_session", "pam_close_session",
             "pam_end"):
    getattr(pam, name).argtypes = [ctypes.c_void_p, ctypes.c_int]


def main(service, user, *steps):
    password = os.environ.get("MFRUITOS_PAM_PASSWORD", "").encode()

    @CONV
    def conversation(count, messages, responses, _data):
        answers = ctypes.cast(libc.calloc(count, ctypes.sizeof(Response)), ctypes.POINTER(Response))
        for i in range(count):
            secret = messages[i].contents.msg_style == PROMPT_ECHO_OFF
            answers[i].resp = libc.strdup(password if secret else b"")
        responses[0] = answers
        return 0

    conv = Conv(conversation, None)
    handle = ctypes.c_void_p()
    status = pam.pam_start(service.encode(), user.encode(), ctypes.byref(conv), ctypes.byref(handle))
    if status != 0:
        sys.exit(f"pam_probe: pam_start: {status}")
    calls = {
        "authenticate": lambda: pam.pam_authenticate(handle, 0),
        "account": lambda: pam.pam_acct_mgmt(handle, 0),
        "open_session": lambda: pam.pam_setcred(handle, ESTABLISH_CRED) or pam.pam_open_session(handle, 0),
    }
    results, opened = {}, False
    for step in steps:
        status = calls[step]()
        results[step] = pam.pam_strerror(handle, status).decode()
        opened = opened or (step == "open_session" and status == 0)
    if opened:
        pam.pam_close_session(handle, 0)
        pam.pam_setcred(handle, DELETE_CRED)
    pam.pam_end(handle, status)
    print(json.dumps(results))


if __name__ == "__main__":
    if len(sys.argv) < 4 or not set(sys.argv[3:]) <= {"authenticate", "account", "open_session"}:
        sys.exit(__doc__)
    main(*sys.argv[1:])

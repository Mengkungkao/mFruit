"""USB devices for test_hardware.py, made with umockdev.

umockdev puts a /sys, a /dev and udev events of its own before the programs
that run with its library preloaded, and the one that makes the devices has to
be such a program too. So this is a process of its own:

    LD_PRELOAD=libumockdev-preload.so.0 python3 fakeusb.py

It prints the folder of the devices, which goes to the program under test as
$UMOCKDEV_DIR, then does what each line it reads says, a JSON list with a
Testbed method and its arguments, and answers with the result as JSON.
"""

import json
import sys

import gi

gi.require_version("UMockdev", "1.0")
from gi.repository import UMockdev  # noqa: E402

METHODS = ("add_device", "remove_device", "uevent")


def main():
    bed = UMockdev.Testbed.new()
    if not UMockdev.in_mock_environment():
        sys.exit("fakeusb.py: run it with libumockdev-preload.so.0 preloaded")
    print(json.dumps(bed.get_root_dir()), flush=True)
    for line in sys.stdin:
        method, *arguments = json.loads(line)
        assert method in METHODS, method
        print(json.dumps(getattr(bed, method)(*arguments)), flush=True)


if __name__ == "__main__":
    main()

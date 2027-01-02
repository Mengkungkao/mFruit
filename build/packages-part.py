#!/usr/bin/env python3
"""Names the packages of one part, for building the parts side by side.

    build/packages-part.py 2/5     the packages of the second part of five
    build/packages-part.py         all of them

Every package under packages/ is in exactly one part, also one that is not in
WEIGHTS: that only makes the parts more even.
"""
import sys
from pathlib import Path

PACKAGES = Path(__file__).resolve().parents[1] / "packages"

# About how many seconds a package took in CI on 2027-01-02, with the start of
# its container and lintian.
DEFAULT = 40
WEIGHTS = {
    "mfruitos-shell": 440,
    "mfruitos-settings": 310,
    "mfruitos-store": 255,
    "mfruitos-processing": 135,
    "mfruitos-lock": 105,
    "mfruitos-gpio": 95,
    "mfruitos-greeter": 70,
}


def packages(folder=PACKAGES):
    return sorted(control.parents[1].name for control in folder.glob("*/debian/control"))


def split(names, count):
    """The heaviest first, each into the part that is the lightest so far."""
    parts = [[] for _ in range(count)]
    sums = [0] * count
    for name in sorted(names, key=lambda name: (-WEIGHTS.get(name, DEFAULT), name)):
        lightest = sums.index(min(sums))
        parts[lightest].append(name)
        sums[lightest] += WEIGHTS.get(name, DEFAULT)
    return [sorted(part) for part in parts]


def main(args):
    if not args:
        names = packages()
    else:
        try:
            part, count = map(int, args[0].split("/"))
        except ValueError:
            part = count = 0
        if len(args) != 1 or not 1 <= part <= count:
            sys.exit("usage: build/packages-part.py [<part>/<parts>], such as 2/5")
        names = split(packages(), count)[part - 1]
    print("\n".join(names))


if __name__ == "__main__":
    main(sys.argv[1:])

#!/usr/bin/python3
"""Print a command block that a page marks with <!-- test: NAME -->.

    doc-block.py docs/convert.md bootstrap

Tests run the commands that the documentation gives, rather than copies of
them, so that the page and the test cannot drift apart.
"""

import re
import sys
import textwrap


def blocks(text):
    pattern = re.compile(r"^( *)<!-- test: ([a-z-]+)(?: (\d+))? -->\n\1```sh\n(.*?)\n\1```$", re.M | re.S)
    for match in pattern.finditer(text):
        yield match.group(2), textwrap.dedent(match.group(4)) + "\n"


def main():
    path, name = sys.argv[1:]
    found = [body for label, body in blocks(open(path).read()) if label == name]
    if not found:
        sys.exit(f"{path} has no block marked <!-- test: {name} -->")
    sys.stdout.write("".join(found))


if __name__ == "__main__":
    main()

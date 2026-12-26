"""Every package's changelog and description, before a build finds out:
lintian refuses an entry that is not dated after the one before it, and a
description's line of more than 80 characters."""

import re
from email.utils import parsedate_to_datetime
from pathlib import Path

import pytest

PACKAGES = Path(__file__).resolve().parent.parent / "packages"
CHANGELOGS = sorted(PACKAGES.glob("*/debian/changelog"))


def test_there_are_changelogs():
    assert CHANGELOGS


@pytest.mark.parametrize("path", CHANGELOGS, ids=lambda path: path.parent.parent.name)
def test_entries_are_dated_in_order(path):
    text = path.read_text()
    heads = re.findall(r"^(\S+) \(([^)]+)\) \S+; urgency=\w+$", text, re.M)
    dates = [parsedate_to_datetime(date) for date in re.findall(r"^ -- .*>  (.*)$", text, re.M)]
    assert heads and len(heads) == len(dates)
    assert {name for name, _ in heads} == {path.parent.parent.name}
    assert len({version for _, version in heads}) == len(heads), heads
    for (_, version), date, before in zip(heads, dates, dates[1:]):
        assert date > before, f"{version} is dated {date}, not after {before}"


@pytest.mark.parametrize("path", sorted(PACKAGES.glob("*/debian/control")), ids=lambda path: path.parent.parent.name)
def test_description_lines_are_short(path):
    description = re.search(r"^Description:.*\n((?: .*\n)+)", path.read_text(), re.M)
    assert description
    # Without the space each starts with.
    assert [line for line in description.group(1).splitlines() if len(line) > 81] == []

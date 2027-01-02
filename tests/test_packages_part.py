"""CI builds the packages in parts side by side (build/packages-part.py): each
package is in exactly one of them, and CI runs them all."""
import importlib.util
import re
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "build/packages-part.py"
CI = (REPO / ".github/workflows/ci.yml").read_text()

spec = importlib.util.spec_from_file_location("packages_part", SCRIPT)
part = importlib.util.module_from_spec(spec)
spec.loader.exec_module(part)


def run(*args):
    return subprocess.run([SCRIPT, *args], capture_output=True, text=True)


def test_without_a_part_it_names_every_package():
    names = [path.parents[1].name for path in (REPO / "packages").glob("*/debian/control")]
    assert run().stdout.split() == sorted(names)


@pytest.mark.parametrize("count", [1, 2, 5, 40])
def test_every_package_is_in_one_part(count):
    parts = [run(f"{k}/{count}").stdout.split() for k in range(1, count + 1)]
    assert sorted(sum(parts, [])) == part.packages()


def test_a_package_without_a_weight_is_built_too():
    parts = part.split(["mfruitos-shell", "new-one", "new-two"], 2)
    assert parts == [["mfruitos-shell"], ["new-one", "new-two"]]


@pytest.mark.parametrize("args", [["0/5"], ["6/5"], ["2"], ["x/y"], ["1/2", "3"]])
def test_a_wrong_part_is_refused(args):
    done = run(*args)
    assert done.returncode != 0 and done.stdout == "" and "usage" in done.stderr


def test_the_weights_are_of_packages_there_are():
    assert set(part.WEIGHTS) <= set(part.packages())


def test_ci_builds_every_part():
    [parts] = re.findall(r"^        part: \[([\d, ]+)\]$", CI, re.M)
    [count] = re.findall(r"make packages PART=\$\{\{ matrix\.part \}\}/(\d+)$", CI, re.M)
    assert [int(k) for k in parts.split(",")] == list(range(1, int(count) + 1))


def test_the_required_check_waits_for_every_job():
    """It runs also when a job before it failed: GitHub counts a check that is
    skipped as passed."""
    jobs = re.split(r"^  (\w+):$", CI[CI.index("\njobs:\n"):], flags=re.M)
    jobs = dict(zip(jobs[1::2], jobs[2::2]))
    last = next(name for name, text in jobs.items() if "    name: Build and test (arm64)\n" in text)
    [needs] = re.findall(r"^    needs: \[(.*)\]$", jobs[last], re.M)
    assert set(needs.split(", ")) == set(jobs) - {last}
    assert "\n    if: always()\n" in jobs[last]
    assert f'[ "$RESULTS" = "{" ".join(["success"] * (len(jobs) - 1))}" ]' in jobs[last]

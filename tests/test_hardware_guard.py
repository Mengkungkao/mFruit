"""Tests for tests/hardware-guard.sh."""

import subprocess
from pathlib import Path

import pytest

GUARD = Path(__file__).with_name("hardware-guard.sh")
REPO = Path(__file__).resolve().parent.parent

# Built from parts so that this file does not trip the guard.
CHIP = "gpio" + "chip4"
SPI = "/dev/" + "spidev0.0"


def run_guard(cwd):
    return subprocess.run(
        ["sh", str(GUARD)], cwd=cwd, capture_output=True, text=True
    )


@pytest.fixture
def repo(tmp_path):
    subprocess.run(["git", "init", "-q"], cwd=tmp_path, check=True)
    return tmp_path


def add(repo, path, text):
    target = repo / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text)
    subprocess.run(["git", "add", path], cwd=repo, check=True)


def test_clean_code_passes(repo):
    add(repo, "desktop/shell.py", "print('hello')\n")
    assert run_guard(repo).returncode == 0


@pytest.mark.parametrize("text", [CHIP, SPI, CHIP.upper()])
def test_hardware_value_outside_hardware_fails(repo, text):
    add(repo, "platform/service.py", f"DEVICE = '{text}'\n")
    result = run_guard(repo)
    assert result.returncode == 1
    assert "platform/service.py:1:" in result.stdout


@pytest.mark.parametrize("path", ["hardware/profiles/raspberry-pi-4/board.conf", "docs/notes.md",
                                  "packages/mfruitos-x/upstream/demo/pins.py"])
def test_hardware_and_docs_are_allowed(repo, path):
    add(repo, path, f"{CHIP}\n{SPI}\n")
    assert run_guard(repo).returncode == 0


def test_only_a_packages_own_upstream_folder_is_allowed(repo):
    add(repo, "desktop/upstream/pins.py", CHIP)
    assert run_guard(repo).returncode == 1


def test_chip_word_without_number_passes(repo):
    add(repo, "platform/gpio.py", "label = 'gpio" + "chip'\n")
    assert run_guard(repo).returncode == 0


def test_untracked_files_are_ignored(repo):
    (repo / "scratch.py").write_text(SPI)
    assert run_guard(repo).returncode == 0


def test_this_repository_passes():
    result = run_guard(REPO)
    assert result.returncode == 0, result.stdout + result.stderr

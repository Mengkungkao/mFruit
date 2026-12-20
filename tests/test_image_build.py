"""The pi-gen setup for the mFruit OS image: the pinned submodule, the config,
the stage, and build/image.sh run against a stand-in for Docker. The real
build runs in the Image workflow, and tests/image/check-image.sh checks what it
makes."""

import os
import re
import stat
import subprocess
from pathlib import Path

import pytest

TOP = Path(__file__).resolve().parent.parent
PIGEN = TOP / "build" / "pi-gen"
CONFIG = TOP / "build" / "pi-gen-config"
STAGE = TOP / "build" / "pi-gen-stage"

# The only settings the config may make. Everything else keeps the defaults
# Raspberry Pi OS Lite is built with, first boot and Imager customisation
# included.
CONFIG_SETTINGS = {
    "IMG_NAME": "mfruitos",
    "PI_GEN_RELEASE": "mFruit OS",
    "RELEASE": "trixie",
    "TARGET_HOSTNAME": "mfruit",
    "STAGE_LIST": "stage0 stage1 stage2 stage-mfruitos",
    "DEPLOY_COMPRESSION": "xz",
}

needs_pigen = pytest.mark.skipif(
    not (PIGEN / "build-docker.sh").exists(),
    reason="build/pi-gen is not checked out: git submodule update --init build/pi-gen",
)


def git(*args):
    return subprocess.run(
        ["git", "-C", str(TOP), *args], check=True, capture_output=True, text=True
    ).stdout


def pinned_commit():
    mode, commit, _stage, path = git("ls-files", "--stage", "build/pi-gen").split()
    assert (mode, path) == ("160000", "build/pi-gen"), "build/pi-gen is not a submodule"
    return commit


def test_submodule_is_pi_gens_arm64_branch():
    entries = dict(
        line.split(" ", 1)
        for line in git("config", "-f", ".gitmodules", "--get-regexp", r"^submodule\.build/pi-gen\.").splitlines()
    )
    assert entries == {
        "submodule.build/pi-gen.path": "build/pi-gen",
        "submodule.build/pi-gen.url": "https://github.com/RPi-Distro/pi-gen.git",
        "submodule.build/pi-gen.branch": "arm64",
    }


def test_readme_records_the_pinned_commit():
    commit = pinned_commit()
    readme = (STAGE / "README.md").read_text()
    assert f"`{commit}`" in readme, "build/pi-gen-stage/README.md must name the pinned commit"


@needs_pigen
def test_checkout_is_the_pinned_commit():
    head = subprocess.run(
        ["git", "-C", str(PIGEN), "rev-parse", "HEAD"], check=True, capture_output=True, text=True
    ).stdout.strip()
    assert head == pinned_commit()


def sourced_config():
    """The config's settings as bash sees them after sourcing it, as pi-gen does."""
    names = " ".join(CONFIG_SETTINGS)
    script = f'set -eu; . "$1"; for v in {names}; do printf "%s=%s\\n" "$v" "${{!v-}}"; done'
    out = subprocess.run(
        ["bash", "-c", script, "bash", str(CONFIG)], check=True, capture_output=True, text=True
    ).stdout
    return dict(line.split("=", 1) for line in out.splitlines())


def test_config_values():
    assert sourced_config() == CONFIG_SETTINGS


def test_config_sets_nothing_else():
    assigned = re.findall(r"^\s*(?:export\s+)?([A-Za-z_][A-Za-z0-9_]*)=", CONFIG.read_text(), re.M)
    assert sorted(assigned) == sorted(CONFIG_SETTINGS)


def test_stage_list_is_lite_then_mfruitos():
    stages = CONFIG_SETTINGS["STAGE_LIST"].split()
    assert stages[:3] == ["stage0", "stage1", "stage2"]
    assert stages[-1] == "stage-mfruitos"


def test_stage_prerun_is_executable_and_copies_stage2():
    mode = git("ls-files", "--stage", "build/pi-gen-stage/prerun.sh").split()[0]
    assert mode == "100755"
    assert "copy_previous" in (STAGE / "prerun.sh").read_text()


STAND_IN = r"""#!/bin/bash
# A stand-in for docker: logs each call; build keeps a copy of the context;
# cp hands back the deploy folder from $STANDIN/fake as a tar stream.
printf '%s\n' "$*" >>"$STANDIN/calls"
case $1 in
	ps|info|rm) ;;
	build) cp -R "${!#}" "$STANDIN/context" ;;
	run) printf '%s\n' "$@" >"$STANDIN/run-args" ;;
	cp) tar -C "$STANDIN/fake" -cf - deploy ;;
	logs) echo "stand-in log" ;;
	*) echo "stand-in docker: unexpected $1" >&2; exit 1 ;;
esac
"""


@needs_pigen
def test_image_sh_runs_pi_gens_build_docker_sh(tmp_path):
    standin = tmp_path / "standin"
    (standin / "fake" / "deploy").mkdir(parents=True)
    for name in ("image_2026-12-20-mfruitos-lite.img.xz", "build.log"):
        (standin / "fake" / "deploy" / name).write_text(name)
    docker = standin / "docker"
    docker.write_text(STAND_IN)
    docker.chmod(0o755)
    out = tmp_path / "out"

    env = dict(os.environ, DOCKER=str(docker), STANDIN=str(standin), MFRUITOS_OUT=str(out))
    run = subprocess.run([str(TOP / "build" / "image.sh")], env=env, capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr

    # The Docker build context is pi-gen at the pinned commit, plus our stage
    # and config, and nothing from an earlier build.
    context = standin / "context"
    commit = pinned_commit()
    listed = subprocess.run(
        ["git", "-C", str(PIGEN), "ls-tree", "-r", "--name-only", commit],
        check=True, capture_output=True, text=True,
    ).stdout.split()
    for name in listed:
        assert (context / name).read_bytes() == (PIGEN / name).read_bytes(), name
    assert (context / "config").read_bytes() == CONFIG.read_bytes()
    for stage in CONFIG_SETTINGS["STAGE_LIST"].split():
        assert (context / stage).is_dir(), f"STAGE_LIST names {stage}, which the build does not have"
    prerun = context / "stage-mfruitos" / "prerun.sh"
    assert prerun.stat().st_mode & stat.S_IXUSR
    assert prerun.read_bytes() == (STAGE / "prerun.sh").read_bytes()
    assert not (context / "deploy").exists() and not (context / "work").exists()

    # The container is privileged, and /etc/rpi-issue will name pi-gen's commit.
    run_args = (standin / "run-args").read_text().splitlines()
    assert "--privileged" in run_args
    assert f"GIT_HASH={commit}" in run_args

    # What pi-gen deployed ends up in the output folder.
    assert sorted(p.name for p in (out / "image").iterdir()) == [
        "build-docker.log", "build.log", "image_2026-12-20-mfruitos-lite.img.xz",
    ]

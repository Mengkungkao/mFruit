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
ARCHIVE_FILES = STAGE / "00-mfruitos-archive" / "files"

# What the mFruit OS stage installs from the archive (prompt 04, task 2), and
# the desktop (prompt 07, task 3).
STAGE_PACKAGES = [
    "mfruitos-minimal",
    "mfruitos-archive",
    "mfruitos-boot-config",
    "mfruitos-plymouth-theme",
    "mfruitos-pi-dev",
    # Recommended by mfruitos-pi-dev, and recommended packages stay out.
    "thonny",
    "mfruitos-firstboot",
    "mfruitos-desktop",
]

# The stage's links to the files the archive packages install.
ARCHIVE_LINKS = {
    "mfruitos.sources": TOP / "packages" / "mfruitos-archive" / "apt" / "mfruitos.sources",
    "dearmor.sh": TOP / "packages" / "mfruitos-keyring" / "debian" / "dearmor.sh",
    "keys": TOP / "packages" / "mfruitos-keyring" / "keys",
}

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


def package_list(path):
    """A pi-gen NN-packages file as pi-gen reads it: comments and blank lines dropped."""
    words = []
    for line in path.read_text().splitlines():
        words += line.split("#", 1)[0].split()
    return words


def test_stage_installs_the_packages_from_the_archive():
    assert package_list(STAGE / "01-mfruitos-packages" / "00-packages-nr") == STAGE_PACKAGES


def test_stage_installs_without_recommends():
    """A -nr list is installed with --no-install-recommends: without the
    recommended packages the image is about 500 MB smaller, so quicker to
    flash. A plain list next to it would bring them back."""
    assert not (STAGE / "01-mfruitos-packages" / "00-packages").exists()


def test_stage_adds_the_archive_before_installing():
    run_sh = git("ls-files", "--stage", "build/pi-gen-stage/00-mfruitos-archive/00-run.sh").split()[0]
    assert run_sh == "100755", "pi-gen skips a NN-run.sh that is not executable"
    assert "apt-get update" in (STAGE / "00-mfruitos-archive" / "01-run-chroot.sh").read_text()
    # pi-gen runs substages in name order.
    substages = sorted(p.name for p in STAGE.iterdir() if p.is_dir())
    assert substages == ["00-mfruitos-archive", "01-mfruitos-packages"]


def test_archive_files_are_the_packages_files():
    for name, target in ARCHIVE_LINKS.items():
        link = ARCHIVE_FILES / name
        assert link.is_symlink(), f"{link} should link to {target}, so the two cannot drift"
        assert link.resolve() == target.resolve()


def test_archive_run_sh_installs_what_the_packages_install(tmp_path):
    """00-run.sh writes the key and the source file byte for byte as
    mfruitos-keyring and mfruitos-archive install them, so dpkg takes them
    over without a conffile question."""
    root = tmp_path / "rootfs"
    (root / "usr" / "share" / "keyrings").mkdir(parents=True)
    (root / "etc" / "apt" / "sources.list.d").mkdir(parents=True)
    env = dict(os.environ, ROOTFS_DIR=str(root))
    subprocess.run(["bash", "00-run.sh"], cwd=STAGE / "00-mfruitos-archive", env=env, check=True)

    keyring_pkg = TOP / "packages" / "mfruitos-keyring"
    # debian/rules builds the keyring with this same command.
    expected_key = subprocess.run(
        "sh debian/dearmor.sh keys/*.asc", shell=True, cwd=keyring_pkg, check=True, capture_output=True
    ).stdout
    key = root / "usr" / "share" / "keyrings" / "mfruitos-archive-keyring.pgp"
    assert key.read_bytes() == expected_key and expected_key
    assert "mfruitos-archive-keyring.pgp usr/share/keyrings/" in (keyring_pkg / "debian" / "install").read_text()
    sources = root / "etc" / "apt" / "sources.list.d" / "mfruitos.sources"
    assert sources.read_bytes() == ARCHIVE_LINKS["mfruitos.sources"].read_bytes()
    for f in (key, sources):
        assert stat.S_IMODE(f.stat().st_mode) == 0o644


def test_stage_exports_the_image():
    out = subprocess.run(
        ["bash", "-c", 'USE_QEMU=0; . "$1"; printf "[%s]" "$IMG_SUFFIX"', "bash", str(STAGE / "EXPORT_IMAGE")],
        check=True, capture_output=True, text=True,
    ).stdout
    assert out == "[]"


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
    for name in ("image_2026-12-20-mfruitos.img.xz", "build.log"):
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
    margin = "export-image/prerun.sh"
    for name in listed:
        if name != margin:
            assert (context / name).read_bytes() == (PIGEN / name).read_bytes(), name
    # One line differs: the free space left on the root file system, 10% of
    # its size plus 200 MB instead of 20% plus 200 MB, so the image is smaller.
    ours = (context / margin).read_text().splitlines()
    theirs = (PIGEN / margin).read_text().splitlines()
    changed = [(a, b) for a, b in zip(theirs, ours) if a != b]
    assert len(ours) == len(theirs) and changed == [(
        'ROOT_MARGIN="$(echo "($ROOT_SIZE * 0.2 + 200 * 1024 * 1024) / 1" | bc)"',
        'ROOT_MARGIN="$(echo "($ROOT_SIZE * 0.1 + 200 * 1024 * 1024) / 1" | bc)"',
    )]
    assert (context / margin).stat().st_mode & stat.S_IXUSR
    assert (context / "config").read_bytes() == CONFIG.read_bytes()
    for stage in CONFIG_SETTINGS["STAGE_LIST"].split():
        assert (context / stage).is_dir(), f"STAGE_LIST names {stage}, which the build does not have"
    prerun = context / "stage-mfruitos" / "prerun.sh"
    assert prerun.stat().st_mode & stat.S_IXUSR
    assert prerun.read_bytes() == (STAGE / "prerun.sh").read_bytes()
    assert not (context / "deploy").exists() and not (context / "work").exists()

    # The stage is all there, its links replaced by the files they point to,
    # which the container could not reach otherwise.
    built = context / "stage-mfruitos"
    for f in STAGE.rglob("*"):
        copy = built / f.relative_to(STAGE)
        assert not copy.is_symlink(), copy
        if f.is_file():
            assert copy.read_bytes() == f.read_bytes(), copy
            assert (copy.stat().st_mode & stat.S_IXUSR) == (f.stat().st_mode & stat.S_IXUSR), copy
    assert (built / "00-mfruitos-archive" / "files" / "keys" / "mfruitos-archive.asc").is_file()

    # Only stage-mfruitos exports an image: stage2's export is turned off.
    assert (context / "stage2" / "SKIP_IMAGES").exists()
    assert (context / "stage2" / "EXPORT_IMAGE").exists()
    assert (built / "EXPORT_IMAGE").exists()

    # The container is privileged, and /etc/rpi-issue will name pi-gen's commit.
    run_args = (standin / "run-args").read_text().splitlines()
    assert "--privileged" in run_args
    assert f"GIT_HASH={commit}" in run_args

    # What pi-gen deployed ends up in the output folder.
    assert sorted(p.name for p in (out / "image").iterdir()) == [
        "build-docker.log", "build.log", "image_2026-12-20-mfruitos.img.xz",
    ]

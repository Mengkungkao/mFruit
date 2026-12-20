"""Tests for packages/mfruitos-venv: the mfruit-venv command and the bash
function that activates the environment it makes.

They run the files from the repository with apt's /usr/bin/python3 and need
its venv module (python3-venv); without it they skip. Nothing here uses the
network: pip installs wheels that tests/conversion/make-wheel.py writes.
pytest, installed with apt, stands for gpiozero: an apt package the
environment must keep. The conversion test (tests/conversion/venv.sh) runs
the installed package on mFruit OS, with the real gpiozero and picamera2 and
"pip install requests" from PyPI.
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-venv"
COMMAND = PKG / "mfruit-venv"
FUNCTION = PKG / "mfruit-venv.bash"
PROFILE = PKG / "profile.d" / "mfruit-venv.sh"
MAKE_WHEEL = REPO / "tests" / "conversion" / "make-wheel.py"
PYTHON = "/usr/bin/python3"
DIST_PACKAGES = "/usr/lib/python3/dist-packages"


def have_venv():
    try:
        return subprocess.run([PYTHON, "-m", "ensurepip", "--version"],
                              capture_output=True).returncode == 0
    except OSError:
        return False


needs_venv = pytest.mark.skipif(not have_venv(), reason="needs /usr/bin/python3 with venv")
needs_bash = pytest.mark.skipif(shutil.which("bash") is None, reason="needs bash")


def apt_pytest():
    out = subprocess.run([PYTHON, "-c", "import pytest; print(pytest.__file__)"],
                         capture_output=True, text=True).stdout.strip()
    return out.startswith(DIST_PACKAGES + "/")


@pytest.fixture(scope="module")
def bindir(tmp_path_factory):
    """A folder with mfruit-venv in it, for PATH."""
    path = tmp_path_factory.mktemp("bin")
    (path / "mfruit-venv").symlink_to(COMMAND)
    return path


def environ(bindir):
    env = {k: v for k, v in os.environ.items()
           if k not in ("VIRTUAL_ENV", "PYTHONHOME", "PYTHONPATH", "MFRUIT_VENV_ACTIVATE")}
    env["PATH"] = f"{bindir}:/usr/bin:/bin"
    env["PIP_DISABLE_PIP_VERSION_CHECK"] = "1"
    env["PIP_NO_INDEX"] = "1"
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    return env


def run(bindir, cwd, *args):
    return subprocess.run([str(COMMAND), *args], cwd=cwd, env=environ(bindir),
                          capture_output=True, text=True)


def bash(bindir, cwd, script, *options):
    """Run script in bash after loading the function, as the profile does."""
    return subprocess.run(
        ["bash", "--norc", "--noprofile", *options, "-c", f'. "{FUNCTION}"\n{script}'],
        cwd=cwd, env=environ(bindir), capture_output=True, text=True)


def wheel(folder, name, version="9.9"):
    out = subprocess.run([sys.executable, str(MAKE_WHEEL), str(folder), name, version],
                         check=True, capture_output=True, text=True)
    return Path(out.stdout.strip())


@pytest.fixture(scope="module")
def env(bindir, tmp_path_factory):
    """One environment made by the command, in a folder with a space in its
    name; the tests that use it put it back as they found it."""
    work = tmp_path_factory.mktemp("work")
    result = run(bindir, work, "my proj")
    assert result.returncode == 0, result.stderr
    return work, work / "my proj", result


# The command line

def test_help(tmp_path):
    result = subprocess.run([str(COMMAND), "--help"], cwd=tmp_path,
                            capture_output=True, text=True)
    assert result.returncode == 0
    assert result.stdout.startswith("Usage: mfruit-venv DIR\n")
    assert "mfruit-venv myproj && pip install requests" in result.stdout
    assert "Install Picamera2 and libcamera with apt, never with pip" in result.stdout
    assert result.stderr == ""


@pytest.mark.parametrize("args", [[], [""], ["a", "b"], ["-x"], ["--prompt", "a"]])
def test_command_line_mistakes(tmp_path, args):
    result = subprocess.run([str(COMMAND), *args], cwd=tmp_path,
                            capture_output=True, text=True)
    assert result.returncode == 2
    assert "Usage: mfruit-venv DIR\nRun mfruit-venv --help for more.\n" in result.stderr
    assert list(tmp_path.iterdir()) == []


# A new environment

@needs_venv
def test_makes_an_environment_that_keeps_apt_packages(env):
    _, path, result = env
    assert result.stdout.startswith("mfruit-venv: made a Python virtual environment in my proj\n")
    config = (path / "pyvenv.cfg").read_text()
    assert "include-system-site-packages = true" in config
    assert "home = /usr/bin" in config
    sys_path = subprocess.run([str(path / "bin" / "python3"), "-c",
                               "import sys; print('\\n'.join(sys.path))"],
                              capture_output=True, text=True, check=True).stdout.split("\n")
    # The environment's own packages come first, then apt's.
    own = [i for i, p in enumerate(sys_path) if p.startswith(f"{path}/lib/")]
    assert own and DIST_PACKAGES in sys_path
    assert own[0] < sys_path.index(DIST_PACKAGES)
    assert (path / "bin" / "pip").exists()


@needs_venv
@pytest.mark.skipif(not apt_pytest(), reason="pytest here is not apt's")
def test_apt_package_imports_in_the_environment(env):
    _, path, _ = env
    origin = subprocess.run([str(path / "bin" / "python3"), "-c",
                             "import pytest; print(pytest.__file__)"],
                            capture_output=True, text=True, check=True).stdout.strip()
    assert origin.startswith(DIST_PACKAGES + "/")


@needs_venv
def test_command_says_how_to_activate(env):
    _, _, result = env
    assert "To use it in this shell, run:\n  source 'my proj/bin/activate'\n" in result.stdout
    assert result.stderr == ""


@needs_venv
def test_runs_again_on_the_same_environment(env, bindir):
    work, path, _ = env
    marker = path / "lib" / "marker"
    marker.write_text("kept\n")
    try:
        result = run(bindir, work, "my proj")
        assert result.returncode == 0, result.stderr
        assert result.stdout.startswith("mfruit-venv: using the Python virtual environment in my proj\n")
        assert marker.read_text() == "kept\n"
    finally:
        marker.unlink()


# The bash function

@needs_venv
@needs_bash
def test_function_makes_activates_and_pip_installs_into_it(bindir, tmp_path):
    """The shape of "mfruit-venv myproj && pip install requests", offline."""
    probe = wheel(tmp_path, "mfruit_probe", "1.0")
    script = f"""
mfruit-venv myproj && pip install -q "{probe}" || exit 1
echo "VIRTUAL_ENV=$VIRTUAL_ENV"
echo "pip=$(command -v pip)"
python -c 'import mfruit_probe; print("probe=" + mfruit_probe.__file__)' || exit 1
deactivate
python3 -c 'import mfruit_probe' 2>/dev/null && echo "probe outside"
echo "after=${{VIRTUAL_ENV-none}}"
"""
    result = bash(bindir, tmp_path, script)
    assert result.returncode == 0, result.stdout + result.stderr
    out = result.stdout
    env_path = tmp_path / "myproj"
    assert "mfruit-venv: made a Python virtual environment in myproj\n" in out
    assert "It is active in this shell: pip install puts packages in it." in out
    assert "source " not in out
    assert f"VIRTUAL_ENV={env_path}\n" in out
    assert f"pip={env_path}/bin/pip\n" in out
    assert f"probe={env_path}/lib/" in out
    assert "probe outside" not in out
    assert "after=none" in out


@needs_venv
@needs_bash
def test_function_activates_an_environment_again(env, bindir):
    work, path, _ = env
    result = bash(bindir, work, 'mfruit-venv "my proj" && echo "VIRTUAL_ENV=$VIRTUAL_ENV"')
    assert result.returncode == 0, result.stderr
    assert "mfruit-venv: using the Python virtual environment in my proj\n" in result.stdout
    assert f"VIRTUAL_ENV={path}\n" in result.stdout


@needs_bash
@pytest.mark.parametrize("args, status", [("--help", 0), ("", 2), ("a b", 2), ("-x", 2)])
def test_function_passes_the_rest_to_the_command(bindir, tmp_path, args, status):
    result = bash(bindir, tmp_path, f'mfruit-venv {args}; echo "status=$? venv=${{VIRTUAL_ENV-none}}"')
    assert f"status={status} venv=none\n" in result.stdout, result.stdout + result.stderr
    assert list(tmp_path.iterdir()) == []


@needs_bash
def test_function_does_not_activate_when_the_command_refuses(bindir, tmp_path):
    (tmp_path / "full").mkdir()
    (tmp_path / "full" / "notes.txt").write_text("mine\n")
    result = bash(bindir, tmp_path, 'mfruit-venv full; echo "status=$? venv=${VIRTUAL_ENV-none}"')
    assert "status=1 venv=none\n" in result.stdout, result.stdout + result.stderr
    assert "activate" not in result.stderr
    assert sorted(p.name for p in (tmp_path / "full").iterdir()) == ["notes.txt"]


@needs_venv
@needs_bash
def test_function_does_not_activate_an_environment_it_refuses(bindir, tmp_path):
    subprocess.run([PYTHON, "-m", "venv", "--without-pip", "plain"], cwd=tmp_path, check=True)
    result = bash(bindir, tmp_path, 'mfruit-venv plain; echo "status=$? venv=${VIRTUAL_ENV-none}"')
    assert "status=1 venv=none\n" in result.stdout, result.stdout + result.stderr
    assert "cannot use the packages installed with apt" in result.stderr


@needs_bash
def test_bash_in_posix_mode_skips_the_function(bindir, tmp_path):
    result = bash(bindir, tmp_path, "type -t mfruit-venv", "--posix")
    assert result.returncode == 0
    assert result.stdout == "file\n"
    assert result.stderr == ""


@needs_bash
@pytest.mark.parametrize("shell, interactive, loaded", [
    ("bash", True, True), ("bash", False, False), ("dash", True, False), ("sh", False, False)])
def test_profile_script_loads_the_function_only_in_interactive_bash(tmp_path, shell, interactive, loaded):
    if shutil.which(shell) is None:
        pytest.skip(f"no {shell}")
    profile = tmp_path / "mfruit-venv.sh"
    text = PROFILE.read_text()
    assert text.count("/usr/share/mfruitos-venv/mfruit-venv.bash") == 2
    profile.write_text(text.replace("/usr/share/mfruitos-venv/mfruit-venv.bash", str(FUNCTION)))
    check = "command -v mfruit-venv >/dev/null && type mfruit-venv | head -n 1"
    args = [shell] + (["--norc", "--noprofile"] if shell == "bash" else []) \
        + (["-i"] if interactive else []) + ["-c", f'. "{profile}"; {check}; echo end']
    result = subprocess.run(args, cwd=tmp_path, capture_output=True, text=True,
                            env={"PATH": "/usr/bin:/bin", "HOME": str(tmp_path)})
    assert result.returncode == 0, result.stderr
    assert result.stdout.endswith("end\n")
    assert ("mfruit-venv is a function" in result.stdout) == loaded


@pytest.mark.parametrize("shell", ["bash", "dash"])
def test_profile_script_is_quiet_once_the_package_is_removed(tmp_path, shell):
    """dpkg keeps /etc/profile.d/mfruit-venv.sh until purge."""
    if shutil.which(shell) is None:
        pytest.skip(f"no {shell}")
    profile = tmp_path / "mfruit-venv.sh"
    profile.write_text(PROFILE.read_text().replace(
        "/usr/share/mfruitos-venv/mfruit-venv.bash", str(tmp_path / "gone.bash")))
    norc = ["--norc", "--noprofile"] if shell == "bash" else []
    result = subprocess.run([shell, *norc, "-i", "-c", f'. "{profile}"; echo "status=$?"'],
                            cwd=tmp_path, capture_output=True, text=True,
                            env={"PATH": "/usr/bin:/bin", "HOME": str(tmp_path)})
    assert result.stdout == "status=0\n"
    assert "mfruit-venv" not in result.stderr


# Folders that are not new

@needs_venv
def test_uses_an_empty_folder(bindir, tmp_path):
    (tmp_path / "empty").mkdir()
    result = run(bindir, tmp_path, "empty")
    assert result.returncode == 0, result.stderr
    assert (tmp_path / "empty" / "pyvenv.cfg").exists()


def test_refuses_a_folder_with_files(bindir, tmp_path):
    (tmp_path / "project").mkdir()
    (tmp_path / "project" / "blink.py").write_text("print('mine')\n")
    result = run(bindir, tmp_path, "project")
    assert result.returncode == 1
    assert result.stderr == (
        "mfruit-venv: project is already there and is not a Python virtual environment.\n"
        "Choose another name, or make the environment inside it: mfruit-venv project/env\n")
    assert sorted(p.name for p in (tmp_path / "project").iterdir()) == ["blink.py"]


def test_refuses_a_file(bindir, tmp_path):
    (tmp_path / "notes").write_text("mine\n")
    result = run(bindir, tmp_path, "notes")
    assert result.returncode == 1
    assert "notes is already there and is not a folder" in result.stderr
    assert (tmp_path / "notes").read_text() == "mine\n"


@needs_venv
def test_refuses_an_environment_without_apt_packages_and_says_how_to_fix_it(bindir, tmp_path):
    subprocess.run([PYTHON, "-m", "venv", "--without-pip", "old env"], cwd=tmp_path, check=True)
    result = run(bindir, tmp_path, "old env")
    assert result.returncode == 1
    fix = "/usr/bin/python3 -m venv --system-site-packages 'old env'"
    assert result.stderr == (
        "mfruit-venv: old env is a Python virtual environment that cannot use the packages "
        "installed with apt.\nTo let it use them, run: " + fix + "\n")
    subprocess.run(fix, shell=True, cwd=tmp_path, check=True, capture_output=True)
    again = run(bindir, tmp_path, "old env")
    assert again.returncode == 0, again.stderr
    assert again.stdout.startswith("mfruit-venv: using the Python virtual environment in old env\n")


@needs_venv
def test_refuses_an_environment_whose_python_is_gone(bindir, tmp_path):
    subprocess.run([PYTHON, "-m", "venv", "--without-pip", "--system-site-packages", "old"],
                   cwd=tmp_path, check=True)
    for name in ("python", "python3"):
        (tmp_path / "old" / "bin" / name).unlink()
    result = run(bindir, tmp_path, "old")
    assert result.returncode == 1
    assert result.stderr == ("mfruit-venv: old was made for a Python version that is no longer "
                             "installed. Make a new one in another folder.\n")


@needs_venv
def test_refuses_an_environment_from_another_python_version(bindir, tmp_path):
    """After an upgrade to a new Python, bin/python3 still runs, but the
    environment's packages, pip among them, are in lib/python3.<old>."""
    subprocess.run([PYTHON, "-m", "venv", "--without-pip", "--system-site-packages", "old"],
                   cwd=tmp_path, check=True)
    (lib,) = (tmp_path / "old" / "lib").glob("python3.*")
    lib.rename(lib.with_name("python3.0"))
    result = run(bindir, tmp_path, "old")
    assert result.returncode == 1
    assert "old was made for a Python version that is no longer installed" in result.stderr


# A copy of the camera stack from pip

@needs_venv
@pytest.mark.parametrize("module", ["picamera2", "libcamera"])
def test_warns_about_a_pip_copy_of_the_camera_stack(env, bindir, tmp_path, module):
    work, path, _ = env
    pip = path / "bin" / "pip"
    subprocess.run([str(pip), "install", "-q", str(wheel(tmp_path, module))],
                   env=environ(bindir), check=True, capture_output=True)
    try:
        result = run(bindir, work, "my proj")
        assert result.returncode == 0, result.stderr
        assert result.stderr.startswith(
            f"mfruit-venv: warning: my proj has its own {module}, installed with pip:\n"
            f"  {path}/lib/")
        assert (f"The Raspberry Pi camera only works with the {module} installed with apt."
                in result.stderr)
        assert result.stderr.endswith(f"  'my proj/bin/pip' uninstall {module}\n")

        activated = bash(bindir, work, 'mfruit-venv "my proj" && echo "VIRTUAL_ENV=$VIRTUAL_ENV"')
        assert f"VIRTUAL_ENV={path}\n" in activated.stdout
        assert f"has its own {module}" in activated.stderr
    finally:
        subprocess.run(f"'my proj/bin/pip' uninstall -y -q {module}", shell=True, cwd=work,
                       env=environ(bindir), check=True, capture_output=True)
    after = run(bindir, work, "my proj")
    assert after.returncode == 0
    assert after.stderr == ""


# The package

def test_package_installs_the_files():
    install = (PKG / "debian" / "install").read_text().split("\n")
    assert "mfruit-venv usr/bin/" in install
    assert "mfruit-venv.bash usr/share/mfruitos-venv/" in install
    assert "profile.d/mfruit-venv.sh etc/profile.d/" in install
    assert (PKG / "debian" / "manpages").read_text().split() == ["mfruit-venv.1"]
    assert os.access(COMMAND, os.X_OK)
    assert COMMAND.read_text().startswith("#!/bin/sh\n")
    # Sourced files: no #! line, so lintian does not want them executable.
    for path in (FUNCTION, PROFILE):
        assert not path.read_text().startswith("#!")


def test_package_depends_on_venv():
    control = (PKG / "debian" / "control").read_text()
    depends = control.split("Depends:", 2)[2].split("\nDescription:")[0]
    assert {d.strip() for d in depends.split(",")} == {
        "python3", "python3-venv", "${misc:Depends}"}


def test_manual_page_renders_without_warnings():
    if shutil.which("man") is None:
        pytest.skip("no man")
    result = subprocess.run(["man", "--warnings", "-l", str(PKG / "mfruit-venv.1")],
                            capture_output=True, text=True,
                            env={"PATH": "/usr/bin:/bin", "MANWIDTH": "80"})
    assert result.returncode == 0
    assert result.stderr == ""
    assert "python3 -m venv --system-site-packages dir" in result.stdout

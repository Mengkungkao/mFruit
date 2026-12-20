# mfruitos-venv

`mfruit-venv`: a Python virtual environment for pip that keeps the Python
packages installed with apt, such as GPIO Zero and Picamera2.

## Why

Trixie's Python is marked as managed by apt (PEP 668), so `pip install`
outside a virtual environment stops with `externally-managed-environment`.
Raspberry Pi's documentation
([Use pip with virtual environments](https://www.raspberrypi.com/documentation/computers/os.html#use-pip-with-virtual-environments))
says to make a virtual environment, and to pass `--system-site-packages` to
keep the packages installed with apt. Without that option, `import gpiozero`
fails in the environment, and the only Picamera2 pip can put there is the
pip version, which does not work with the Raspberry Pi camera.

## Use

```sh
mfruit-venv myproj && pip install requests
python -c "import gpiozero, picamera2, requests"
deactivate
```

- `mfruit-venv DIR` runs `/usr/bin/python3 -m venv --system-site-packages DIR`.
  It uses apt's Python, the one apt's packages are built for, even when
  another `python3` comes first in `PATH`.
- In a bash login shell, such as an SSH session or the console, it then
  activates the environment, so the `pip` and `python` that follow use it.
  `/etc/profile.d/mfruit-venv.sh` loads a bash function, `mfruit-venv.bash`,
  that does this: a program cannot change the shell that runs it. In other
  shells, `mfruit-venv` prints `source DIR/bin/activate` to run instead.
- If `DIR` is already a virtual environment, it checks it and uses it, so
  `mfruit-venv DIR` also goes back to one. It stops and changes nothing if
  `DIR` is an environment that cannot see apt's packages (it prints the
  command that fixes that), one whose Python is gone, a file, or a folder
  with other files in it.
- Each time, it warns if a copy of `picamera2` or `libcamera` from pip, in
  the environment, hides the one apt installed, and prints the
  `pip uninstall` command that removes it. A plain `pip install picamera2`
  does not do that: pip finds apt's copy and adds nothing. A package that
  needs a newer Picamera2, or `pip install --upgrade picamera2`, does.

`man mfruit-venv` has the details. The examples' README in
`/usr/share/doc/mfruitos/examples/` shows it with the examples, and with
Thonny.

## Files

| File | Installed as |
|---|---|
| `mfruit-venv` | `/usr/bin/mfruit-venv` |
| `mfruit-venv.bash` | `/usr/share/mfruitos-venv/mfruit-venv.bash`, the bash function |
| `profile.d/mfruit-venv.sh` | `/etc/profile.d/mfruit-venv.sh`, which loads the function in interactive bash login shells |
| `mfruit-venv.1` | the manual page |

`mfruitos-pi-dev` depends on this package.

## Limits

- **Terminals that start a non-login shell**, such as a desktop terminal
  window, do not read `/etc/profile.d`, so there `mfruit-venv` only prints
  the `source` command. The mFruit OS desktop is a later task.
- **Only bash** gets the function. In zsh, fish or dash, use the printed
  `source` command, or fish's `activate.fish`.
- **A Debian upgrade to a new Python version** breaks environments made
  before it, as it does any virtual environment: their packages, pip among
  them, are in `lib/python3.X` for the old version. `mfruit-venv` says so;
  make a new one.

## Tests

- `tests/test_venv.py` runs the command and the function from the
  repository: a new environment, the function's activation and an offline
  `pip install`, going back to an environment, each refusal, the warning
  about a pip copy of Picamera2 or libcamera, and the profile script in
  bash, bash in POSIX mode and dash.
- The conversion test (`tests/conversion/venv.sh`) installs the package on
  mFruit OS made from Raspberry Pi OS Lite and runs, as an ordinary user in
  a login shell, `mfruit-venv myproj && pip install requests` with PyPI, then
  imports GPIO Zero and Picamera2 from apt and drives an LED on GPIO Zero's
  mock pins.
- `tests/device/venv.sh` runs the same checks on a Pi over SSH.

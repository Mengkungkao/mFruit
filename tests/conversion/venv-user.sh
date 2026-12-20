#!/bin/sh
# The mfruit-venv checks that run as an ordinary user, on mFruit OS with
# mfruitos-venv, GPIO Zero and Picamera2 installed. The conversion test runs
# it in its container (venv.sh) and tests/device/venv.sh runs it on a Pi:
#
#   sh venv-user.sh <folder with make-wheel.py>
#
# It needs PyPI, for "pip install requests". Each check starts a new bash
# login shell, as an SSH session does, and works in a new folder in /tmp.
set -eu

here=${1:?usage: venv-user.sh <folder with make-wheel.py>}
status=0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
dist_packages=/usr/lib/python3/dist-packages
# pip's notice about a newer pip would land in the error output checked below.
export PIP_DISABLE_PIP_VERSION_CHECK=1

pass() { echo "PASS: $*"; }
fail() {
	echo "FAIL: $*"
	status=1
}

# Run $1 in an interactive bash login shell, in $work, with $1 = $work and
# $2 = $here there. Its output goes to $work/out and $work/err. Without a
# terminal, bash says it has no job control: that is left out of err.
login() {
	(cd "$work" && bash -lic "$1" bash "$work" "$here") >"$work/out" 2>"$work/err.all" && rc=0 || rc=$?
	grep -v -e 'cannot set terminal process group' -e 'no job control in this shell' \
		"$work/err.all" >"$work/err" || true
	return "$rc"
}

# $3 is $2, as it should be.
same() {
	if [ "$1" = "$2" ]; then
		pass "$3 is $2"
	else
		fail "$3 is $1, not $2"
	fi
}

show() {
	sed 's/^/    /' "$work/out" "$work/err"
}

# The value of NAME=value, from $work/out.
value() {
	sed -n "s/^$1=//p" "$work/out" | tail -n 1
}

echo "== A login shell has the mfruit-venv function"
if login 'type -t mfruit-venv' && grep -qx function "$work/out"; then
	pass "type -t mfruit-venv: function"
else
	show
	fail "a login shell has no mfruit-venv function"
fi

echo "== mfruit-venv myproj && pip install requests"
if login 'mfruit-venv myproj && pip install requests'; then
	pass "mfruit-venv myproj && pip install requests: $(grep -E '^(Successfully installed|Requirement already satisfied: requests)' "$work/out" | head -n 1)"
else
	show
	fail "mfruit-venv myproj && pip install requests"
fi
if grep -qx 'mfruit-venv: made a Python virtual environment in myproj' "$work/out" &&
	grep -q '^It is active in this shell' "$work/out"; then
	pass "mfruit-venv made myproj and activated it"
else
	show
	fail "mfruit-venv did not say it made and activated myproj"
fi

echo "== In it, GPIO Zero and Picamera2 are apt's, and requests imports"
check='mfruit-venv myproj >/dev/null && python - <<EOF
import sys
import gpiozero, picamera2, requests
from gpiozero import Device, LED
from gpiozero.pins.mock import MockFactory

print("prefix=" + sys.prefix)
print("pip=" + __import__("shutil").which("pip"))
for module in (gpiozero, picamera2, requests):
    print(module.__name__ + "=" + module.__file__)
Device.pin_factory = MockFactory()
led = LED(17)
led.on()
print("lit=" + str(led.is_lit))
EOF'
if login "$check"; then
	same "$(value prefix)" "$work/myproj" "sys.prefix"
	same "$(value pip)" "$work/myproj/bin/pip" "pip"
	for module in gpiozero picamera2; do
		case $(value $module) in
		"$dist_packages"/*) pass "$module is $(value $module), from apt" ;;
		*) fail "$module is $(value $module), not apt's" ;;
		esac
	done
	case $(value requests) in
	"$work/myproj/"*) pass "requests is $(value requests), installed by pip in the environment" ;;
	"$dist_packages"/*) pass "requests is $(value requests): apt had installed it, so pip used that" ;;
	*) fail "requests is $(value requests)" ;;
	esac
	same "$(value lit)" True "an LED on GPIO Zero's mock pins is lit"
else
	show
	fail "importing gpiozero, picamera2 and requests in the environment"
fi

echo "== pip installs into the environment, not the system"
wheel=$(python3 "$here/make-wheel.py" "$work" mfruit_probe 1.0)
if login "mfruit-venv myproj >/dev/null && pip install -q --no-index '$wheel' &&
	python -c 'import mfruit_probe; print(\"probe=\" + mfruit_probe.__file__)' &&
	deactivate && echo \"python3=\$(command -v python3)\""; then
	case $(value probe) in
	"$work/myproj/lib/"*) pass "pip put mfruit_probe in the environment: $(value probe)" ;;
	*) fail "mfruit_probe is $(value probe)" ;;
	esac
	same "$(value python3)" /usr/bin/python3 "after deactivate, python3"
	if /usr/bin/python3 -c 'import mfruit_probe' 2>/dev/null; then
		fail "the system Python imports mfruit_probe"
	else
		pass "the system Python does not see mfruit_probe"
	fi
else
	show
	fail "pip install of a local wheel in the environment"
fi

echo "== pip install picamera2 keeps apt's Picamera2"
if login 'mfruit-venv myproj >/dev/null && pip install picamera2 &&
	python -c "import picamera2; print(\"picamera2=\" + picamera2.__file__)"'; then
	case $(value picamera2) in
	"$dist_packages"/*) pass "pip install picamera2: $(grep -m 1 '^Requirement already satisfied' "$work/out")" ;;
	*) fail "after pip install picamera2, picamera2 is $(value picamera2)" ;;
	esac
else
	show
	fail "pip install picamera2"
fi

echo "== A pip copy of Picamera2 gets a warning"
fake=$(python3 "$here/make-wheel.py" "$work" picamera2 9.9)
if login "mfruit-venv myproj >/dev/null && pip install -q --no-index '$fake' && mfruit-venv myproj"; then
	if grep -q '^mfruit-venv: warning: myproj has its own picamera2, installed with pip:' "$work/err" &&
		grep -q '^  myproj/bin/pip uninstall picamera2$' "$work/err"; then
		pass "mfruit-venv warns about it: $(head -n 1 "$work/err")"
	else
		show
		fail "no warning about the pip copy of picamera2"
	fi
else
	show
	fail "installing a stand-in picamera2 9.9 in the environment"
fi
if login 'myproj/bin/pip uninstall -y -q picamera2 && mfruit-venv myproj >/dev/null &&
	python -c "import picamera2; print(\"picamera2=\" + picamera2.__file__)"' &&
	! grep -q '^mfruit-venv: warning' "$work/err"; then
	case $(value picamera2) in
	"$dist_packages"/*) pass "the printed pip uninstall brings back apt's: $(value picamera2)" ;;
	*) fail "after pip uninstall, picamera2 is $(value picamera2)" ;;
	esac
else
	show
	fail "pip uninstall picamera2"
fi

echo "== Without the function, mfruit-venv says how to activate"
if (cd "$work" && sh -c 'mfruit-venv other') >"$work/out" 2>"$work/err" &&
	grep -qx '  source other/bin/activate' "$work/out"; then
	pass "sh -c 'mfruit-venv other': $(tail -n 1 "$work/out" | sed 's/^ *//')"
else
	show
	fail "mfruit-venv in sh"
fi

exit $status

#!/bin/sh
# mfruitos-venv on mFruit OS: install it with apt, run venv-user.sh as the
# user with ID 1000 in a login shell, as an SSH session would, then remove
# and purge it. The conversion test runs it in its container, as root, after
# pi-dev.sh, which leaves GPIO Zero and Picamera2 installed:
#
#   sh venv.sh <folder with venv-user.sh and make-wheel.py>
set -eu

here=${1:?usage: venv.sh <folder with venv-user.sh and make-wheel.py>}
status=0
profile=/etc/profile.d/mfruit-venv.sh

pass() { echo "PASS: $*"; }
fail() {
	echo "FAIL: $*"
	status=1
}

installed() {
	[ "$(dpkg-query -W -f '${db:Status-Status}' "$1" 2>/dev/null)" = installed ]
}

echo "== Install mfruitos-venv with apt"
if ! apt-get install -y -q mfruitos-venv >/tmp/venv-install.log 2>&1; then
	cat /tmp/venv-install.log
	echo "FAIL: apt-get install mfruitos-venv"
	exit 1
fi
pass "mfruitos-venv $(dpkg-query -W -f '${Version}' mfruitos-venv) is installed"
for package in python3-gpiozero python3-picamera2; do
	if installed "$package"; then
		pass "$package is installed"
	else
		fail "$package is not installed: run pi-dev.sh first"
	fi
done
for file in /usr/bin/mfruit-venv /usr/share/mfruitos-venv/mfruit-venv.bash "$profile" \
	/usr/share/man/man1/mfruit-venv.1.gz; do
	if [ -f "$file" ]; then
		pass "$file"
	else
		fail "$file is missing"
	fi
done

echo "== As an ordinary user"
user=$(id -nu 1000)
# A login session for the user: their own HOME, PATH and profile. In the
# image, the user's shell is nologin until the first boot sets it up, so
# name bash here.
if runuser -l "$user" -s /bin/bash -c "sh $here/venv-user.sh $here"; then
	pass "the checks as $user passed"
else
	fail "a check as $user failed: see the FAIL lines above"
fi

# What a new login shell of the user prints and whether it has the function.
login_shell() {
	runuser -l "$user" -s /bin/bash -c 'bash -lic "type -t mfruit-venv || echo none"' 2>&1 |
		grep -v -e 'cannot set terminal process group' -e 'no job control in this shell'
}

echo "== Removing mfruitos-venv"
apt-get remove -y -q mfruitos-venv >/dev/null
for file in /usr/bin/mfruit-venv /usr/share/mfruitos-venv/mfruit-venv.bash; do
	if [ -e "$file" ]; then
		fail "$file is still there"
	else
		pass "$file is gone"
	fi
done
if [ -f "$profile" ]; then
	pass "$profile stays until purge, as a configuration file"
else
	fail "$profile is gone before purge"
fi
out=$(login_shell)
if [ "$out" = none ]; then
	pass "a login shell starts without errors and has no mfruit-venv"
else
	fail "a login shell after removal prints: $out"
fi

echo "== Purging mfruitos-venv"
apt-get purge -y -q mfruitos-venv >/dev/null
if [ -e "$profile" ]; then
	fail "$profile is still there"
else
	pass "$profile is gone"
fi
out=$(login_shell)
if [ "$out" = none ]; then
	pass "a login shell starts without errors"
else
	fail "a login shell after purge prints: $out"
fi

exit $status

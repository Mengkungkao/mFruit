#!/bin/sh
# Device test for mfruitos-apps, on a Pi, as the person logged in to the mFruit
# OS desktop on the Pi's screen:
#
#   tests/device/apps.sh <user>@<address> [<.deb>]
#   tests/device/apps.sh <user>@<address> --power-cut
#
# The .deb, if given, is installed first: sudo on the Pi asks for the password
# of that user. The first form installs the sample app, updates it, rolls it
# back and uninstalls it, and asks what you see. The second updates it again and
# again until you cut the Pi's power, and after it has started looks at what is
# left; run it a few times.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/apps.sh <user>@<address> [<.deb> | --power-cut]'
host=${1:?$usage}
what=${2:-}
top=$(cd "$(dirname "$0")/../.." && pwd)
log=$top/build/out/device/apps-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"
id=org.mfruitos.Hello
place=/var/tmp/mfruit-apps-test

say() { echo "$*" | tee -a "$log"; }
on_pi() { ssh -o IPQoS=none "$host" "$@"; }

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) say "PASS: the owner says yes: $1" ;;
	*) say "FAIL: the owner says no: $1" ;;
	esac
}

# check <text that is to be there> <command on the Pi>
check() {
	output=$(on_pi "$2" 2>&1 </dev/null) || true
	case $output in
	*"$1"*) say "PASS: $2" ;;
	*) say "FAIL: $2: no '$1' in: $output" ;;
	esac
}

packed=$(mktemp -d)
trap 'rm -rf "$packed"' EXIT
"$top/platform/apps/example/pack.sh" "$packed"
on_pi "mkdir -p $place"
scp -q -o IPQoS=none "$packed"/*.mfruitapp "$host:$place/"

if [ "$what" = --power-cut ]; then
	on_pi "mfruit-app list | grep -q $id" || check Installed "mfruit-app install --yes $place/hello-1.0.mfruitapp"
	say "Updating without end. Cut the Pi's power now, and switch it on again."
	# Back to 1.0 and forward, with 20 MB of data to copy each time.
	on_pi "d=~/.local/share/mfruitos/apps/$id/data; [ -e \$d/large ] || head -c 20000000 /dev/urandom >\$d/large
		[ -e \$d/sum ] || sha256sum <\$d/large >\$d/sum; sync
		while :; do
			mfruit-app update --yes $place/hello-1.1.mfruitapp && mfruit-app rollback $id &&
				mfruit-app uninstall $id && mfruit-app install --yes $place/hello-1.0.mfruitapp || exit
		done" >>"$log" 2>&1 </dev/null || true
	say "The connection has ended. Waiting for the Pi."
	until on_pi -o ConnectTimeout=5 true 2>/dev/null; do sleep 5; done
	on_pi "mfruit-app list; ls -laR ~/.local/share/mfruitos/apps | head -40" | tee -a "$log"
	check "the data is whole" "d=~/.local/share/mfruitos/apps/$id/data; sha256sum <\$d/large | cmp - \$d/sum && echo the data is whole"
	# An installation finishes or clears away what was left; none is damaged.
	on_pi "mfruit-app list" | grep -q "$id  1.1" || check Installed "mfruit-app install --yes $place/hello-1.1.mfruitapp"
	check "$id  1.1  Hello" "mfruit-app list"
	check "whole" "cd ~/.local/share/mfruitos/apps/$id/versions && for v in *; do tar -tzf $place/hello-\${v%-*}.mfruitapp >/dev/null &&
		tar -xOzf $place/hello-\${v%-*}.mfruitapp ./Hello.qml | cmp - \$v/Hello.qml || exit; done; echo whole"
	say "Saved in $log. The app stays for another go; mfruit-app uninstall --delete-data $id removes it."
	exit
fi

if [ -n "$what" ]; then
	scp -q -o IPQoS=none "$what" "$host:$place/"
	ssh -t -o IPQoS=none "$host" "sudo apt-get install -y --allow-downgrades $place/$(basename "$what")"
fi
check "mfruit-app 0" "mfruit-app --version"
check "Hello 1.0" "mfruit-app install --yes $place/hello-1.0.mfruitapp"
ask "Is Hello on the home screen, and does it open and say version 1.0? Close it then"
check "Hello 1.1" "mfruit-app update --yes $place/hello-1.1.mfruitapp"
ask "Does Hello say version 1.1 now, with the count going on? Leave it open for 10 seconds, and close it"
check "Hello 1.0" "mfruit-app rollback $id"
ask "Does Hello say version 1.0 again? Close it"
check "Hello 1.2" "mfruit-app update --yes $place/hello-1.2.mfruitapp"
ask "Open Hello: does a notification say that 1.2 did not start, and does version 1.0 open? Close it"
check "Uninstalled" "mfruit-app uninstall --delete-data $id"
ask "Has Hello left the home screen?"
say "Saved in $log"

#!/bin/sh
# Device test for the Appearance page of mfruitos-settings: how the desktop
# of a Pi looks, with the owner at it. Over SSH, as the person logged in to
# the mFruit OS desktop on the Pi:
#
#   tests/device/appearance.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-theme 0.12,
# mfruitos-desktop-theme 0.5, mfruitos-shell 0.18 and mfruitos-settings 0.7,
# or later): sudo on the Pi asks for the password of that user; type it when
# asked. The shell is started again then: apps that are open stay open.
#
# The test opens Settings at its Appearance page on the Pi's screen, with its
# debug messages on, and asks the owner to choose light and dark, an accent
# colour, a drawing and a picture of their own, and what they see: what the
# shell draws on the graphics chip (blur, soft shadows) cannot be tested
# elsewhere. What was chosen is read from GNOME's settings (dconf). Then the
# owner logs out and in, and it must all be as it was chosen. At the end the
# look is put back as it was before the test; a picture that was there is
# only put back while its file is.
#
# The session is saved in build/out/device/; it has the names of the picture
# files Settings made, not of the owner's.
set -eu

usage='usage: tests/device/appearance.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/appearance-$stamp.log
unit=mfruit-settings-appearance-test
shell=mfruit-shell.service
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

yes_or_no() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) return 0 ;;
	*) return 1 ;;
	esac
}

ask() { if yes_or_no "$1"; then say "PASS: $2"; else say "FAIL: not $2"; fi; }

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# What the app has logged since this test began.
app_log() {
	# shellcheck disable=SC2029 # $unit and $since expand here on purpose
	ssh "$host" "journalctl --user-unit=$unit --since=@$since --no-pager -o short-iso-precise" 2>/dev/null
}

# A key of GNOME's settings, as it was set; empty for the default.
key() {
	# shellcheck disable=SC2029 # $1 expands here on purpose
	ssh "$host" "dconf read /org/gnome/desktop/$1" 2>/dev/null || true
}

scheme() { key interface/color-scheme; }
accent() { key interface/accent-color; }
theme() { key interface/gtk-theme; }
light_picture() { key background/picture-uri; }
dark_picture() { key background/picture-uri-dark; }
look() { echo "$(scheme) $(accent) $(theme) $(light_picture) $(dark_picture)"; }

# The theme that labwc's file names, for title bars.
labwc_theme() {
	ssh "$host" "sed -n 's/.*<name>\\(mFruit[^<]*\\)<.*/\\1/p' ~/.config/labwc/rc.xml" 2>/dev/null || true
}

copies() { ssh "$host" 'ls ~/.local/share/mfruitos/wallpapers' 2>/dev/null || true; }

# Puts a key back as it was ("" for the default).
put_back() {
	if [ -n "$2" ]; then
		# shellcheck disable=SC2029 # expands here on purpose
		ssh "$host" "dconf write /org/gnome/desktop/$1 \"$2\""
	else
		# shellcheck disable=SC2029 # expands here on purpose
		ssh "$host" "dconf reset /org/gnome/desktop/$1"
	fi
}

# check <what it is> <what it must be> <words>
check() {
	if [ "$1" = "$2" ]; then say "PASS: $3"; else say "FAIL: not $3: it is ${1:-the default}, not $2"; fi
}

is_active() {
	# shellcheck disable=SC2029 # $1 expands here on purpose
	[ "$(ssh "$host" "systemctl --user is-active $1" 2>/dev/null)" = active ]
}

desktop() {
	# shellcheck disable=SC2016 # expands on the Pi
	ssh "$host" 'pgrep -u "$(id -u)" -x labwc' 2>/dev/null || true
}

open_settings() {
	# shellcheck disable=SC2029 # $unit expands here on purpose
	ssh "$host" "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
		systemd-run --user --quiet --collect --unit=$unit \
		--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings appearance" 2>&1 | tee -a "$log"
	sleep 4
	if is_active "$unit"; then
		say "PASS: Settings is running"
	else
		say "FAIL: Settings is not running"
		app_log | tail -n 20 | tee -a "$log"
		exit 1
	fi
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'
since=$(ssh "$host" date +%s)

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
	# run has the exit status of tee, not of apt.
	for deb in "$@"; do
		package=$(dpkg-deb -f "$deb" Package)
		wanted=$(dpkg-deb -f "$deb" Version)
		# shellcheck disable=SC2029 # $package expands here on purpose
		installed=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || installed=no
		if [ "$installed" != "$wanted" ]; then
			say "FAIL: $package $wanted did not install (the Pi has: $installed); apt says why above"
			exit 1
		fi
	done
	# The Pi may be switched off without shutting down.
	ssh "$host" sync
	say "PASS: installed"
fi

for need in mfruitos-theme:0.12 mfruitos-desktop-theme:0.5 mfruitos-shell:0.18 mfruitos-settings:0.7; do
	package=${need%:*}
	# shellcheck disable=SC2029 # $package expands here on purpose
	version=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "INFO: $package $version"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
labwc=$(desktop)
if [ -n "$labwc" ]; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

say "== As it is now"
was_scheme=$(scheme)
was_accent=$(accent)
was_light=$(light_picture)
was_dark=$(dark_picture)
say "INFO: $(look)"

if [ $# -gt 0 ]; then
	say "== The new shell"
	run "systemctl --user restart $shell"
	sleep 6
	if is_active "$shell"; then say "PASS: the shell runs"; else say "FAIL: the shell does not run"; fi
fi

say "== Settings at its Appearance page"
open_settings
ask "Does the page have Light and Dark, nine colours, and the wallpapers Accent, Citrus, Dusk, Hills, Orchard and Stone, with the ones in use marked?" \
	"the page shows how it looks now"

say "== Light and dark"
wait_for_owner "On the Pi: open the file manager too, so that both windows can be seen. Go back to Settings and choose Light, if it is dark."
wait_for_owner "Now choose Dark, and watch the file manager."
check "$(scheme)" "'prefer-dark'" "dark is set"
ask "Did Settings, the file manager, its title bar, the status bar and the dock all turn dark, at once?" \
	"everything open turned dark at once"
wait_for_owner "Choose Light again."
check "$(scheme)" "'default'" "light is set"

say "== The accent colour"
wait_for_owner "Choose Blue (the first)."
check "$(accent)" "'blue'" "the accent is blue"
check "$(theme)" "'mFruit-Blue'" "GTK apps have the blue theme"
check "$(labwc_theme)" "mFruit-Blue" "labwc has the blue theme"
ask "Is the folder selected in the file manager's side pane, or its highlight, blue now, without starting it again?" \
	"an app that was open took the accent"
wait_for_owner "Choose Yellow (the fourth): in light it is a dark gold."
ask "Can text in that colour be read well, such as Settings at the top left?" "yellow can be read in light"
wait_for_owner "Choose the colour you like for the rest of the test."

say "== A drawing"
wait_for_owner "Choose Orchard, or another drawing, and press Super+D to see the home screen."
case $(light_picture) in
*/backgrounds/mfruitos/*-light.svg*) say "PASS: the wallpaper is $(light_picture)" ;;
*) say "FAIL: the wallpaper is $(light_picture)" ;;
esac
ask "Is the drawing sharp, all over the screen, with the apps' names white and easy to read?" \
	"the drawing and the names are right"
ask "Do the names have a soft shadow, with no box or hard edge around them?" "the names have a soft shadow"
ask "Do the status bar and the dock show the drawing blurred behind them, and Control Centre too (Super+S)?" \
	"the panels blur the drawing"
wait_for_owner "Press Super+D again, choose Dark, look at the home screen, and choose Light or Dark as you like."
ask "Did the drawing change to its dark version?" "the drawing has a dark version"

say "== A picture of your own"
made=
if ! yes_or_no "Is there a photo on the Pi, or on a USB stick in it? (With no, the test makes a picture.)"; then
	made=yes
	ssh "$host" 'python3 -I -' <<'EOP' && say "INFO: made mfruit-test-picture.png in the home folder"
import pathlib, struct, zlib
w, h = 4000, 3000
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
z = zlib.compressobj(1)
data = b"".join(z.compress(b"\0" + bytes(c for x in range(0, w, 8) for c in (x * 255 // w, y * 255 // h, 140) * 8))
                for y in range(h)) + z.flush()
(pathlib.Path.home() / "mfruit-test-picture.png").write_bytes(
    b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", data)
    + chunk(b"IEND", b""))
EOP
fi
wait_for_owner "Tap Choose a Picture, find it (Pictures, Downloads, Home or the USB stick, along the top) and tap it."
sleep 3
case $(light_picture) in
*/.local/share/mfruitos/wallpapers/picture-*) say "PASS: the wallpaper is Settings' own copy" ;;
*) say "FAIL: the wallpaper is $(light_picture)" ;;
esac
check "$(dark_picture)" "$(light_picture)" "the same picture is for light and for dark"
if [ "$(copies | wc -l)" = 1 ]; then say "PASS: there is one copy: $(copies)"; else say "FAIL: the copies are: $(copies)"; fi
# shellcheck disable=SC2016 # expands on the Pi
run 'ls -l ~/.local/share/mfruitos/wallpapers; ps -o rss=,args= -C qml | sed "s/^/shell, kB: /"'
ask "Is the picture the wallpaper, the right way up, filling the screen, within a few seconds?" "one's own picture works"
ask "On the home screen (Super+D), can the apps' names be read over it?" "the names can be read over a photo"
ask "Does the desktop feel as quick as before: Control Centre, search, moving a window?" "a photo does not slow it"

say "== The next login"
before=$(look)
ssh "$host" sync
wait_for_owner "On the Pi: log out (Control Centre, Power, Log Out) and log in again."
again=$(desktop)
if [ -n "$again" ] && [ "$again" != "$labwc" ]; then say "PASS: logged in again"; else say "FAIL: not logged in again"; fi
check "$(look)" "$before" "the look is the one chosen"
ask "Did the desktop come up with that colour and that picture at once, without another one first?" \
	"the look is there from the start"

say "== Putting it back"
put_back interface/color-scheme "$was_scheme"
put_back interface/accent-color "$was_accent"
put_back background/picture-uri "$was_light"
put_back background/picture-uri-dark "$was_dark"
if [ -n "$made" ]; then ssh "$host" 'rm -f ~/mfruit-test-picture.png'; fi
sleep 2
say "INFO: $(look)"
ask "Does the desktop look as before the test?" "it is as it was"
ssh "$host" sync

say "== The logs"
app_log >>"$log"
# shellcheck disable=SC2029 # $shell and $since expand here on purpose
shell_log() { ssh "$host" "journalctl --user-unit=$shell --since=@$since --no-pager -o short-iso-precise" 2>/dev/null; }
shell_log >>"$log"
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user stop $unit" 2>/dev/null || true
if { app_log; shell_log; } | grep -E '\.qml:[0-9]+' | grep -q .; then
	say "FAIL: QML warnings in the logs"
else
	say "PASS: no QML warnings"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

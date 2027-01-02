#!/bin/sh
# Device test for the mFruit OS session: boot -> login screen -> labwc
# session with the shell (the background, the status bar, the dock, the home
# screen, search, the app switcher, Control Centre and notifications), and
# the shell comes back when it is killed. Over SSH, with a screen and a
# keyboard on the Pi:
#
#   tests/device/session.sh <user>@<address>
#
# Install the packages first and reboot once (sudo apt install
# mfruitos-desktop; sudo reboot), so that mfruitos-boot-to-desktop has made
# the graphical target the default. Then run this (if you are logged in on
# the Pi's screen, it waits for you to log out). It checks that the Pi
# booted to the login screen on VT 1, asks you to log in on the Pi's own
# screen as <user> and to say what you see, then checks the session: labwc,
# the session's systemd target and the shell, how long the login took, and how
# the desktop came in. It asks you to arrange the home
# screen and to find and start an app with search (the Super key), and times
# search from the shell's messages against 300 ms. It asks you to open
# Chromium and the file manager from the dock, to try their buttons, full
# screen, halves and the dock's menu, and to close them. It starts an
# app in the session. With an app open it asks you about the dock: under a
# window in full screen, and brought up over it from the screen's bottom edge;
# behind a plain window, and brought forward over it. It sends a
# notification with notify-send and asks you to
# try the app switcher (Alt+Tab, Super+Tab), Control Centre (all but Wi-Fi,
# which may carry this SSH connection) and Do Not Disturb, and to pull the
# HDMI cable out and push it back in. With Dark Mode on it asks you to start
# Command, Processing and Thonny, and whether they open as they should. It kills
# the shell twice (SIGTERM, then SIGKILL) and checks that each time the shell has drawn its
# background, status bar and dock again within 3 seconds and that the app is
# still running. Last, it asks you to shut the Pi down from Control Centre
# and watch the screen. <user> reads the shell's log in the system journal, as
# Raspberry Pi OS's first user (in the adm group) can.
#
# Everything is saved in build/out/device/session-<time>/.
set -eu

usage='usage: tests/device/session.sh <user>@<address>'
host=${1:?$usage}
user=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
out=$top/build/out/device/session-$stamp
log=$out/session.log
mkdir -p "$out"
failed=0

say() { echo "$*" | tee -a "$log"; }
pass() { say "PASS: $*"; }
fail() {
	say "FAIL: $*"
	failed=1
}

# SSH hands the Pi's shell one line made of the arguments joined by spaces,
# and that shell splits it again: an argument with spaces or a ; in it must
# be quoted inside the string, as in on_pi "notify-send 'Two words' 'More'".
on_pi() {
	echo "\$ $*" >>"$log"
	# shellcheck disable=SC2029 # the arguments are the command to run on the Pi
	ssh "$host" "$@" 2>>"$log"
}

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	echo "$1 -> $answer" >>"$log"
	case $answer in y | Y | yes) return 0 ;; *) return 1 ;; esac
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
on_pi 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r' | tee -a "$log"
# shellcheck disable=SC2016 # expands on the Pi
on_pi 'dpkg-query -W -f "\${Package} \${Version}\n" mfruitos-greeter mfruitos-session mfruitos-shell \
	mfruitos-desktop-theme mfruitos-theme mfruitos-desktop labwc cage greetd' | tee -a "$log" || {
	fail "the mFruit OS desktop packages are not all installed (sudo apt install mfruitos-desktop)"
	exit 1
}

say "== Boot to the login screen"
if [ "$(on_pi systemctl get-default)" = graphical.target ]; then
	pass "graphical.target is the default"
else
	fail "the default target is $(on_pi systemctl get-default), not graphical.target"
fi
if on_pi test -e /var/lib/mfruitos-greeter/boot-to-desktop; then
	pass "mfruitos-boot-to-desktop has run"
else
	fail "mfruitos-boot-to-desktop has not run"
fi
if [ "$(on_pi systemctl is-active greetd)" = active ]; then
	pass "greetd is running"
else
	fail "greetd is $(on_pi systemctl is-active greetd || true)"
fi
on_pi systemd-analyze >>"$log" 2>&1 || true
on_pi systemd-analyze critical-chain greetd.service >>"$log" 2>&1 || true
say "$(on_pi systemd-analyze | head -1)"

session_of() {
	# The newest logind session of $1 that has a seat (the screen, not SSH).
	on_pi "loginctl list-sessions --no-legend | awk '\$3 == \"$1\" && \$4 == \"seat0\" {print \$1}' | tail -1"
}

greeter=$(session_of _greetd)
# Still logged in from before: the login screen comes back once you log out.
if [ -z "$greeter" ] && [ -n "$(session_of "$user")" ]; then
	say "$user is logged in on the Pi's screen. Log out (Control Centre, Power, Log Out) to get the login screen;"
	say "do not log in again yet. Waiting up to 10 minutes."
	i=0
	while [ -z "$greeter" ] && [ $i -lt 300 ]; do
		sleep 2
		i=$((i + 1))
		greeter=$(session_of _greetd)
	done
	# cage and the login screen start just after the greeter's session.
	sleep 3
fi
if [ -n "$greeter" ] && on_pi pgrep -u _greetd -f mfruitos-greeter/Main.qml >/dev/null; then
	pass "the login screen runs as _greetd in cage (session $greeter)"
else
	fail "no login screen runs: no seat session of _greetd with mfruitos-greeter"
fi
# The login screen is on VT 1, in place of the text login on tty1. Checked
# before any question: once you log in, its session is gone.
if [ -n "$greeter" ] && [ "$(on_pi loginctl show-session "$greeter" -p VTNr --value)" = 1 ]; then
	pass "the login screen is on VT 1"
else
	fail "the login screen is not on VT 1"
fi
if ask "Does the Pi's screen show the mFruit OS login screen (time, date, $user, password field)? Do not log in yet."; then
	pass "you see the login screen"
else
	fail "you do not see the login screen"
fi
if [ "$(on_pi systemctl is-active getty@tty1.service || true)" != active ]; then
	pass "no text login runs on tty1"
else
	fail "the text login on tty1 runs"
fi
if ask "Watch this boot again if you can: between the boot logo and the login screen, did NO text or terminal show?"; then
	pass "no text showed between the boot logo and the login screen"
else
	fail "text showed between the boot logo and the login screen"
fi
if ask "Click the password field: does NO keyboard come up? Then click the small keyboard at the bottom left: did an on-screen keyboard come up, and does its down arrow put it away?"; then
	pass "with a keyboard connected, only the button opens the login screen's on-screen keyboard"
else
	fail "the login screen's on-screen keyboard does not follow its button, or opens by itself with a keyboard connected"
fi
if ask "Unplug your keyboard (or its USB receiver; leave the mouse), wait 2 seconds, and click the password field. Did the on-screen keyboard come up, and do its keys type into the field? Clear the field and plug the keyboard in again: did it go?"; then
	pass "with no keyboard connected, the password field opens the on-screen keyboard"
else
	fail "the login screen's on-screen keyboard does not follow the keyboard being unplugged and plugged in"
fi

say "== Log in"
say "Log in on the Pi's screen as $user now. Waiting up to 15 minutes."
session=
i=0
while [ $i -lt 450 ]; do
	session=$(session_of "$user")
	if [ -n "$session" ]; then
		break
	fi
	sleep 2
	i=$((i + 1))
done
if [ -z "$session" ]; then
	fail "$user did not log in on the screen within 15 minutes"
	exit 1
fi
sleep 5
on_pi loginctl show-session "$session" >"$out/logind-session.txt" 2>&1 || true
if [ "$(on_pi loginctl show-session "$session" -p Type --value)" = wayland ]; then
	pass "a Wayland session for $user (session $session)"
else
	fail "session $session is not a Wayland session"
fi
if on_pi pgrep -u "$user" -x labwc >/dev/null; then
	pass "labwc runs"
else
	fail "labwc does not run"
fi
for unit in mfruitos-session.target graphical-session.target mfruit-shell.service; do
	state=$(on_pi systemctl --user is-active "$unit" || true)
	if [ "$state" = active ]; then
		pass "$unit is active"
	else
		fail "$unit is $state"
	fi
done
on_pi systemctl --user status mfruit-shell.service --no-pager >>"$log" 2>&1 || true
if ask "After the password, did an indicator turn where the password field was for about a second, then the login screen fade to black?"; then
	pass "the login screen showed it was logging in, then faded to black"
else
	fail "no indicator after the password, or no fade to black"
fi
if ask "From the password to the desktop, was there no text and no blinking cursor on the screen at any point?"; then
	pass "no text between the login screen and the desktop"
else
	fail "text showed between the login screen and the desktop"
fi
# What greetd's session printed: labwc's output goes to the journal, not the
# screen.
on_pi journalctl -b --no-pager -o short-precise -t labwc -t mfruitos-greeter >"$out/greeter-labwc-journal.txt" 2>&1 || true
# How long that took, from greetd opening the session until the desktop is in
# place: on the monotonic clock, for the Pi has no clock of its own and the
# time jumps when it reaches a time server.
on_pi journalctl -b --no-pager -o short-monotonic \
	| grep -E 'greetd.*session opened|mfruitos-preload|mfruit-shell.service|mfruit-shell: (background|in place) on' \
	>"$out/login-timeline.txt" 2>&1 || true
took=$(awk -v user="$user" '
	{ line = $0; sub(/^\[ */, "", line); at = line + 0 }
	index($0, "greetd:session): session opened for user " user "(") { login = at; done = 0 }
	/mfruit-shell: in place on/ && login && !done { done = at }
	END { if (done) printf "%.1f", done - login }' "$out/login-timeline.txt")
if [ -z "$took" ]; then
	fail "the shell did not log that the desktop is in place"
elif awk -v took="$took" 'BEGIN { exit !(took < 4) }'; then
	pass "the desktop was in place $took s after the login (under 4 s)"
else
	fail "the desktop was in place only $took s after the login (over 4 s)"
fi
if [ "$(on_pi systemctl show mfruitos-preload.service -p Result --value || true)" = success ] \
	&& on_pi systemctl is-enabled --quiet mfruitos-preload.service; then
	pass "the desktop's files were read into memory beside the login screen"
else
	fail "mfruitos-preload.service failed, or is not enabled"
fi
if ask "After the black, did the whole desktop fade in at once (the wallpaper, the app icons, the status bar and the dock), while the dock moved up from the bottom, all starting and ending together, smoothly?"; then
	pass "the desktop came in as one"
else
	fail "the desktop did not come in as one"
fi
# The shell's home screen and search messages, with their times: on from
# here to the end of the search questions, so that what you do on the
# desktop from now on is timed, even ahead of the questions.
on_pi "systemctl --user set-environment \
	'QT_LOGGING_RULES=mfruit.shell.search.debug=true;mfruit.shell.home.debug=true'" >>"$log" 2>&1 || true
on_pi systemctl --user restart mfruit-shell.service >>"$log" 2>&1 || true
sleep 3
since=$(on_pi date +%s)
if ask "Does the screen show the mFruit OS desktop background, and no login screen?"; then
	pass "you see the desktop"
else
	fail "you do not see the desktop"
fi
if ask "Is there a status bar along the top, with Home (or the app in front) on the left, and icons, then the date and time, on the right?"; then
	pass "you see the status bar"
else
	fail "you do not see the status bar"
fi
if ask "Is there a dock along the bottom, in the middle (it may be empty if none of its apps is installed)?"; then
	pass "you see the dock"
else
	fail "you do not see the dock"
fi

say "== The status bar's menus and the keyboard"
# The status bar's, its menus' and the keyboard's messages: on for this part
# only.
on_pi "systemctl --user set-environment \
	'QT_LOGGING_RULES=mfruit.shell.statusbar.debug=true;mfruit.shell.statusmenu.debug=true;mfruit.shell.controlcentre.debug=true'" \
	>>"$log" 2>&1 || true
since=$(on_pi date +%s)
on_pi systemctl --user restart mfruit-shell.service >>"$log" 2>&1 || true
sleep 3
if ask "Is the status bar a little taller than before, with larger text, and from the right: the date and time, two switches (Control Centre), then the battery if the Pi has one, the volume, Bluetooth, Wi-Fi, a keyboard and a magnifying glass?"; then
	pass "you see the status bar's items"
else
	fail "the status bar's items are not as they should be"
fi
if ask "Click the Wi-Fi icon. Did a small frosted menu drop under it, with a Wi-Fi switch and the network in use (or Ethernet)?"; then
	pass "the Wi-Fi menu opens under its icon"
else
	fail "the Wi-Fi menu does not open under its icon"
fi
if ask "With the menu open, move the pointer along the bar onto the Bluetooth icon, then the volume. Did each open its own menu as the pointer came onto it (Bluetooth's devices; the volume slider and Mute)?"; then
	pass "moving along the bar switches menus"
else
	fail "moving along the bar does not switch menus"
fi
if ask "Drag the volume slider in the Sound menu. Does the volume icon in the status bar follow? Then press Escape: did the menu close?"; then
	pass "the Sound menu sets the volume, and Escape closes it"
else
	fail "the Sound menu does not set the volume, or Escape does not close it"
fi
if ask "Click the Wi-Fi icon, then click it again. Did the menu open, then close? With no menu open, move the pointer along the icons: does nothing open?"; then
	pass "a second click closes the menu, and the pointer alone opens nothing"
else
	fail "the menu did not close on a second click, or the pointer alone opened one"
fi
if ask "Click the two switches. Did Control Centre open, with the status bar still bright above it? Now click the date and time: did Control Centre close and Notification Centre open? Click the date and time again: did it close?"; then
	pass "the bar stays within reach under Control Centre and Notification Centre"
else
	fail "the bar did not switch between Control Centre and Notification Centre"
fi
if on_pi test -e /etc/xdg/autostart/squeekboard.desktop; then
	if ask "Click the keyboard icon. Did Raspberry Pi's on-screen keyboard come up along the bottom of the screen? Click the keyboard icon again: did it go?"; then
		pass "the Keyboard button shows and hides the on-screen keyboard"
	else
		fail "the Keyboard button does not show and hide the on-screen keyboard"
	fi
	if ask "With your keyboard plugged in: open Chromium and click in its address bar, then in a page's search box. Did the on-screen keyboard stay away both times?"; then
		pass "with a keyboard connected, a text field does not open the on-screen keyboard"
	else
		fail "the on-screen keyboard opened by itself with a keyboard connected"
	fi
	if ask "Click the keyboard icon, then click in Chromium's address bar and type two letters on the on-screen keyboard. Did it stay, and did the letters appear? Click the keyboard icon again: did it go?"; then
		pass "the on-screen keyboard from the button stays for a text field, and types"
	else
		fail "the on-screen keyboard from the button does not stay for a text field, or does not type"
	fi
	if ask "Unplug your keyboard (or its USB receiver; leave the mouse), wait 2 seconds, and click in Chromium's address bar. Did the on-screen keyboard come up by itself? Plug the keyboard in again: did it go?"; then
		pass "with no keyboard connected, a text field opens the on-screen keyboard"
	else
		fail "the on-screen keyboard does not follow the keyboard being unplugged and plugged in"
	fi
elif ask "There is no on-screen keyboard file (raspi-config's Onscreen Keyboard option is off). Is there NO keyboard icon in the status bar?"; then
	pass "with the on-screen keyboard off, the status bar shows no keyboard button"
else
	fail "the status bar shows a keyboard button with the on-screen keyboard off"
fi
if ask "Click on an app's window (or open one), then look at the left of the status bar. Does it show that app's name in bold?"; then
	pass "the status bar names the app in front"
else
	fail "the status bar does not name the app in front"
fi
on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" --no-pager \
	>"$out/status-bar-journal.txt" 2>&1 || true
for line in 'status bar: items' 'status menu: wifi open' 'status bar: front app'; do
	if grep -qF "$line" "$out/status-bar-journal.txt"; then
		pass "the shell logged: $(grep -F "$line" "$out/status-bar-journal.txt" | tail -1 | sed 's/.*mfruit-shell[^:]*: //')"
	else
		fail "the shell did not log \"$line\""
	fi
done
if on_pi test -e /etc/xdg/autostart/squeekboard.desktop; then
	if grep -qF 'keyboard: shown' "$out/status-bar-journal.txt"; then
		pass "the shell logged: keyboard: shown"
	else
		fail "the shell did not log \"keyboard: shown\""
	fi
	if grep -qF 'keyboard: opens by itself' "$out/status-bar-journal.txt"; then
		pass "the shell saw the keyboard unplugged"
	else
		fail "the shell did not log \"keyboard: opens by itself\""
	fi
fi
on_pi systemctl --user unset-environment QT_LOGGING_RULES >>"$log" 2>&1 || true
on_pi systemctl --user restart mfruit-shell.service >>"$log" 2>&1 || true
sleep 3

say "== The home screen and search"
if ask "Does the home screen show the installed apps as icons, with a Search pill under them?"; then
	pass "you see the home screen"
else
	fail "you do not see the home screen"
fi
if ask "Press and hold an app until the icons jiggle, drag it onto another app, let go, then tap Done. Did the two go into a folder?"; then
	pass "dragging an app onto another made a folder"
else
	fail "dragging an app onto another did not make a folder"
fi
if on_pi test -s .config/mfruitos/home.json; then
	pass "the home screen's layout was saved in ~/.config/mfruitos/home.json"
else
	fail "the home screen's layout was not saved"
fi
if ask "Press and release the Super key on its own. Did search open, ready to type in?"; then
	pass "the Super key opens search"
else
	fail "the Super key does not open search"
fi
if ask "Type the first letters of an app (thon for Thonny, say) and press Return. Did search close and the app open?"; then
	pass "search found and started the app"
else
	fail "search did not find and start the app"
fi
# What the Super key adds before the shell: labwc runs busctl, which calls
# the shell. Timed on the Pi (search opens and closes again).
call=$(on_pi sh -s <<'EOF'
ms() { echo $(($(date +%s%N) / 1000000)); }
toggle() { busctl --user call org.mfruitos.Shell /org/mfruitos/Shell org.mfruitos.Shell ToggleSearch; }
start=$(ms)
toggle && echo $(($(ms) - start))
sleep 1
toggle
EOF
) || call=-
times=$(on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" -o cat --no-pager |
	grep -E 'search: (shown in|"|started)' || true)
echo "$times" >>"$log"
shown=$(echo "$times" | sed -n 's/.*search: shown in \([0-9]*\) ms.*/\1/p' | head -1)
slowest=$(echo "$times" | sed -n 's/.*apps in \([0-9.]*\) ms.*/\1/p' | sort -n | tail -1)
started=$(echo "$times" | sed -n 's/.*search: started .* in \([0-9]*\) ms.*/\1/p' | tail -1)
if [ -n "$shown" ] && [ -n "$slowest" ] && [ -n "$started" ] && [ "${call:--}" != - ]; then
	total=$(echo "$call $shown $slowest $started" | awk '{ printf "%d", $1 + $2 + $3 + $4 + 0.5 }')
	detail="busctl $call ms, shown in $shown ms, slowest search $slowest ms, app started in $started ms"
	if [ "$total" -lt 300 ]; then
		pass "search: from the Super key to the app started, the shell took $total ms ($detail)"
	else
		fail "search took $total ms, over 300 ms ($detail)"
	fi
elif [ "$(on_pi systemctl --user is-active mfruit-shell.service || true)" != active ]; then
	fail "the shell is not running: no search times (see home-search-journal.txt)"
else
	fail "no search times in the shell's journal (busctl: ${call:--} ms)"
fi
on_pi systemctl --user unset-environment QT_LOGGING_RULES >>"$log" 2>&1 || true
on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" --no-pager >"$out/home-search-journal.txt" \
	2>&1 || true

say "== Chromium and the file manager"
# mfruitos-desktop brings them; the dock pins them.
for app in chromium pcmanfm; do
	# shellcheck disable=SC2016 # expands on the Pi
	if [ "$(on_pi dpkg-query -W -f '\${Status}' "$app" 2>/dev/null || true)" = "install ok installed" ]; then
		pass "$app is installed"
	else
		fail "$app is not installed (sudo apt install mfruitos-desktop)"
	fi
done
if ask "Tap the Chromium icon in the dock. Did Chromium open and show a page? Put it in full screen with the green button (on a built-in screen it is already): does it reach from the status bar to the bottom edge, without a title bar, with its red, yellow and green buttons at the left of the status bar?"; then
	pass "Chromium opened from the dock, and fills the screen with its buttons in the status bar"
else
	fail "Chromium did not open, or not fill the screen with its buttons in the status bar"
fi

say "== The dock over apps"
# The dock on the desktop sits under the apps' windows; the one in front
# comes over them when the pointer or a finger brings it forward. The shell
# logs each change.
since=$(on_pi date +%s)
if ask "Move the pointer up onto Chromium. A moment later, did the dock slide down out of sight, smoothly, leaving Chromium down to the bottom edge?"; then
	pass "the dock went below the edge under a maximised window"
else
	fail "the dock did not go below the edge under a maximised window"
fi
if ask "Move the pointer to the very bottom edge of the screen, under the middle. Did the dock slide up over Chromium, smoothly, with a small shadow?"; then
	pass "the bottom edge brought the dock up over the maximised window"
else
	fail "the bottom edge did not bring the dock up over the maximised window"
fi
if ask "Move the pointer along the dock's icons, then up onto Chromium. Did the icons grow under it with the app's name, and the dock slide away a moment after the pointer left?"; then
	pass "the dock in front works and goes after the pointer leaves"
else
	fail "the dock in front did not work, or did not go"
fi
if ask "Click the green button in the status bar, so that Chromium is a plain window, with the three buttons at the left of its own title bar. If it does not reach the dock, drag it by its title bar down over part of the dock. Is the dock behind Chromium, showing only where Chromium leaves room?"; then
	pass "the dock stays behind a plain window"
else
	fail "the dock is not behind a plain window"
fi
if ask "Move the pointer onto the part of the dock you can see, or to the bottom edge under it. Did the whole dock come forward over Chromium, fading in where it is?"; then
	pass "the pointer brought the dock forward over the plain window"
else
	fail "the pointer did not bring the dock forward over the plain window"
fi
if ask "Move the pointer up onto Chromium. A moment later, did the dock go back behind Chromium?"; then
	pass "the dock went back behind the plain window"
else
	fail "the dock did not go back behind the plain window"
fi
if ask "Through all of this, was the dock smooth: no flicker, no jump, never two docks showing, and no marks left on Chromium?"; then
	pass "the dock was smooth"
else
	fail "the dock flickered, jumped or left marks"
fi
if ask "Click the green button in Chromium's title bar. Is Chromium in full screen again, with the dock out of sight?"; then
	pass "maximised again, over the dock"
else
	fail "maximised again, the dock did not go out of sight"
fi
on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" --no-pager >"$out/dock-journal.txt" 2>&1 || true
for line in "dock hidden on" "dock behind the windows on" "dock brought forward on" "dock sent back on"; do
	if grep -qF "$line" "$out/dock-journal.txt"; then
		pass "the shell logged: $(grep -F "$line" "$out/dock-journal.txt" | tail -1 | sed 's/.*mfruit-shell: //')"
	else
		fail "the shell did not log \"$line\" (see dock-journal.txt)"
	fi
done
if ask "Bring the dock up from the bottom edge and tap the file manager's icon. Did it open (on a monitor as a window) and show your home folder?"; then
	pass "the file manager opened from the dock"
else
	fail "the file manager did not open from the dock"
fi
if ask "Drag the file manager by its title bar to the left edge of the screen: did it take the left half? Right-click its green button and choose Right Half: did it go to the right half, with its title bar? (On a small screen answer y if both happened.)"; then
	pass "halves of the screen, by dragging and by the green button"
else
	fail "a half of the screen did not work"
fi
if ask "Click its yellow button: did it go away? Click its icon in the dock: is it back, where it was?"; then
	pass "minimise, and back from the dock"
else
	fail "minimise, or back from the dock, did not work"
fi
if ask "Put the file manager in full screen with the green button, close it with the red one in the status bar, and open it again from the dock. Is it in full screen again? Make it a window again with the green button in the status bar."; then
	pass "an app opens as it was left"
else
	fail "an app did not open as it was left"
fi
if ask "Right-click the file manager in the dock (or hold it with a finger). Is there a menu with Minimise, Full Screen, Remove from Dock, Quit and, last and red, Terminate? Choose Remove from Dock, then Add to Dock from the same menu: is it still in the dock?"; then
	pass "the dock's menu takes an app out and adds it"
else
	fail "the dock's menu did not take an app out and add it"
fi
if ask "On the home screen (Super+D), hold an app and drag it onto the dock: is it in the dock, and no longer on the home screen? Take it out again with its menu: is it back on the home screen? (Super+D again after that.)"; then
	pass "an app dragged onto the dock is added"
else
	fail "an app dragged onto the dock was not added, or did not come back"
fi
if ask "With a window open that is not in full screen, move the mouse onto the dock and off it, a few times. Is there only ever one dock, that looks the same before, during and after? If you have two screens: open an app in full screen on one. On the other, which shows the home screen, move the mouse to the bottom edge. Does no second dock come up there?"; then
	pass "only one dock is seen at a time"
else
	fail "two docks were seen"
fi
if ask "On the home screen, with no icons jiggling, swipe up from the file manager in the dock. Does it stay in the dock, and does nothing start? Open an app and swipe up from the bottom edge with a finger, if you have a touch screen: does the dock come, with all its apps in place?"; then
	pass "a swipe up from the dock takes no app along"
else
	fail "a swipe up from the dock moved or started an app"
fi
if ask "Hold an empty place on the home screen until the icons jiggle. Drag the file manager in the dock to the right, past the app beside it. Do the others slide aside, and do the two swap places? Now drag it up onto the home screen: do the icons there make room, and is it where you let it go, and no longer in the dock (unless it is open)? Hold it and drag it back into the middle of the dock: is it there, between two apps? (Tap Done after that.)"; then
	pass "apps are dragged along, out of and into the dock"
else
	fail "dragging apps along, out of or into the dock did not work"
fi
if ask "Hold an empty place on the home screen until the icons jiggle. Drag an app from the dock to the right side of the home screen and hold it there. Does the next page come, and is the app on it where you let it go? Open a folder, hold an app in it and drag it onto the dock. Does its icon stay under the pointer all the way, does the folder close, and is the app in the dock?"; then
	pass "apps are dragged to another page, and from a folder into the dock"
else
	fail "dragging to another page, or from a folder into the dock, did not work"
fi
if ask "Start Calculator or another small app from the home screen. In its dock menu choose Terminate: does it ask once more? Press it again: did the app end at once?"; then
	pass "Terminate asks twice and ends the app"
else
	fail "Terminate did not ask twice, or did not end the app"
fi
if ask "Does the file manager look like the rest of mFruit OS: a plain bar with one-colour icons (a folder with a plus among them), and a grey side pane with a soft highlight on Home Folder?"; then
	pass "the file manager has the shell's look"
else
	fail "the file manager does not have the shell's look"
fi
if ask "Close both with their red buttons: in the title bar, or in the status bar when in full screen. Did both close, and their dots under the dock icons go?"; then
	pass "Chromium and the file manager closed"
else
	fail "Chromium and the file manager did not close cleanly"
fi

say "== An app, and the shell killed"
# An app in the session, outside the shell's service, as the shell will
# start apps.
on_pi systemd-run --user --unit=mfruit-session-probe --collect mfruit-gallery >>"$log" 2>&1 || true
sleep 5
if [ "$(on_pi systemctl --user is-active mfruit-session-probe.service || true)" = active ]; then
	pass "the Gallery runs as an app in the session"
else
	fail "the Gallery did not start in the session"
fi
if ask "Did the Gallery open as a window with the three buttons at the left (on a built-in screen: in full screen, its buttons in the status bar)?"; then
	pass "the app opened as it should on this screen"
else
	fail "the app did not open as it should on this screen"
fi
if ask "Bring the dock up with the pointer at the bottom edge. Does it show an icon for the Gallery, with a dot under it?"; then
	pass "the dock shows the app running"
else
	fail "the dock does not show the app running"
fi

say "== The app switcher, Control Centre and notifications"
# Their messages: on for this part only.
on_pi "systemctl --user set-environment 'QT_LOGGING_RULES=mfruit.shell.switcher.debug=true;\
mfruit.shell.controlcentre.debug=true;mfruit.shell.notifications.debug=true'" >>"$log" 2>&1 || true
on_pi systemctl --user restart mfruit-shell.service >>"$log" 2>&1 || true
sleep 3
since=$(on_pi date +%s)
# The done-when: notify-send from a terminal (here over SSH) shows a banner.
if on_pi command -v notify-send >/dev/null; then
	on_pi "notify-send 'Hello from mFruit OS' 'Sent with notify-send from a terminal'" >>"$log" 2>&1 || true
	if ask "Did a banner saying \"Hello from mFruit OS\" slide in from the right edge, at the top right under the status bar, and slide out again after a few seconds?"; then
		pass "notify-send from a terminal shows a banner"
	else
		fail "notify-send did not show a banner"
	fi
else
	fail "notify-send is not on the Pi: sudo apt install libnotify-bin, then run this again"
fi
if on_pi command -v notify-send >/dev/null; then
	on_pi "notify-send 'One' 'Put the pointer on me'; notify-send 'Two' 'Put the pointer on me'; notify-send 'Three' 'Put the pointer on me'" >>"$log" 2>&1 || true
	if ask "Three banners came. Put the pointer on one before they go: do they stay, with a small close button at the top left corner of that one? Move it away: do they slide out to the right? (Answer n if they went before you got there, and run this again.)"; then
		pass "banners stay under the pointer, then slide out"
	else
		fail "banners did not stay under the pointer, or did not slide out"
	fi
	on_pi "notify-send -t 30000 'Swipe me' 'To the right'" >>"$log" 2>&1 || true
	if ask "A banner says \"Swipe me\". Click on an app or the wallpaper just left of it: does the click go there? Drag the banner to the right with the mouse or a finger: does it go?"; then
		pass "a swipe puts a banner away, and clicks beside it reach what is there"
	else
		fail "a swipe or a click beside the banner went wrong"
	fi
fi
if ask "Click the date and time at the top right (or press Super+N). Does Notification Centre slide in at the right edge, without dimming the screen, with those notifications as one stack? Click the stack: does it open, and does Show Less close it? Press Escape: does the panel slide out?"; then
	pass "Notification Centre keeps the notifications, as a stack"
else
	fail "Notification Centre does not show the notifications as it should"
fi
if ask "Hold Alt and press Tab. Do cards of the open windows show (the Gallery and the app search opened)?"; then
	pass "Alt+Tab shows the app switcher"
else
	fail "Alt+Tab does not show the app switcher"
fi
if ask "Let go of Alt. Did the other window come forward?"; then
	pass "letting go of Alt brings the chosen window forward"
else
	fail "letting go of Alt does not switch windows"
fi
if ask "Press Alt+Tab quickly a few times. Does each go back to the window used before, with no cards flashing up?"; then
	pass "a quick Alt+Tab switches to the window used before"
else
	fail "a quick Alt+Tab does not switch as it should"
fi
if ask "Hold Alt and keep Tab held down too for a few seconds. Does the choice move along the cards at a steady pace you can follow, about five a second? Let go of both."; then
	pass "a held Tab moves along the cards at a steady pace"
else
	fail "a held Tab does not move along the cards at a steady pace"
fi
if ask "Hold Alt, press Tab until the app search opened is chosen (not the Gallery), press Q, let go. Did that app close?"; then
	pass "Q in the app switcher closes an app"
else
	fail "Q in the app switcher does not close the app"
fi
if ask "Press Super+Tab and let go. Do the cards stay? Tap the Gallery's card. Did it come forward?"; then
	pass "Super+Tab shows the app switcher until a window is chosen"
else
	fail "Super+Tab does not show the app switcher as it should"
fi
if ask "Click the two switches near the right of the status bar (or press Super+S). Does one card show Wi-Fi and Bluetooth together at the top left, a bell (Do Not Disturb) and a moon (Dark Mode) beside them, a wide Sound slider with a speaker, and Power at the bottom, with nothing cut off?"; then
	pass "Control Centre opens, with all its buttons in one card"
else
	fail "Control Centre does not open as it should"
fi
# A brightness slider only for a screen with a backlight (not HDMI).
if on_pi 'ls /sys/class/backlight 2>/dev/null | grep -q .'; then
	if ask "Is there a wide Brightness slider with a sun above Sound? Drag it left and right: does the screen dim and brighten, never going dark?"; then
		pass "Control Centre sets the screen's brightness"
	else
		fail "Control Centre does not set the screen's brightness"
	fi
elif ask "Is there no brightness slider (this screen has no backlight)?"; then
	pass "no brightness slider for a screen without a backlight"
else
	fail "a brightness slider shows for a screen without a backlight"
fi
# Not Wi-Fi: the Pi may be on Wi-Fi, and this SSH connection with it.
if ask "Tap Bluetooth off, then on again. Did the Bluetooth icon in the status bar go and come back?"; then
	pass "Control Centre turns Bluetooth off and on"
else
	fail "Control Centre does not turn Bluetooth off and on"
fi
if ask "Drag the volume slider. Does the volume icon in the status bar follow?"; then
	pass "Control Centre sets the volume"
else
	fail "Control Centre does not set the volume"
fi
if ask "Tap the arrow at the right of Sound. Does the card show the speakers and the microphones, with a tick at the ones in use? Tap the arrow at the top left: are the buttons back?"; then
	pass "the output and the microphone are on a page of their own"
else
	fail "the page for the output and the microphone does not open or close"
fi
if ask "Tap Power. Does the card show Log Out, Restart and Shut Down, and has nothing happened yet? Go back with the arrow at the top left."; then
	pass "Power shows its three choices, and does nothing by itself"
else
	fail "Power does not show its three choices as it should"
fi
if ask "Tap the speaker at the left of the volume slider. Does the slider go empty, with the speaker crossed out, there and in the status bar? Tap it again: is the sound level back?"; then
	pass "a tap on the volume's speaker mutes and unmutes"
else
	fail "a tap on the volume's speaker does not mute and unmute"
fi
if ask "Tap the moon (Dark Mode). Do the status bar, the dock, Control Centre and the Gallery's title bar turn dark?"; then
	pass "Dark Mode turns the shell and labwc's title bars dark"
else
	fail "Dark Mode does not turn everything dark"
fi
# What GTK apps and labwc are told. The image has no gsettings command
# (libglib2.0-bin): dconf's reads the same values.
appearance() {
	# shellcheck disable=SC2016 # expands on the Pi
	on_pi 'for key in color-scheme gtk-theme; do
		gsettings get org.gnome.desktop.interface $key 2>/dev/null ||
			dconf read /org/gnome/desktop/interface/$key 2>/dev/null || echo "?"
	done; sed -n "s|.*<name>\(.*\)</name>.*|\1|p" .config/labwc/rc.xml 2>/dev/null | head -1' | tr '\n' ' '
}
told=$(appearance)
if [ "$told" = "'prefer-dark' 'mFruit-Dark' mFruit-Dark " ]; then
	pass "GTK apps and labwc are told: $told"
else
	fail "GTK apps and labwc are told $told, not 'prefer-dark' 'mFruit-Dark' mFruit-Dark"
fi
# Apps started while Dark Mode is on: the shell gives terminals their
# colours, mfruitos-desktop's plug-in gives Thonny its dark theme.
if ask "Close Control Centre. Close Command, Processing and Thonny if they are open, then start Command from search. Is its window dark, with text that is easy to read?"; then
	pass "Command starts dark in Dark Mode"
else
	fail "Command does not start dark in Dark Mode"
fi
if ask "Start Processing from search. Is it dark and easy to read: one line for each app, its name first, the chosen line orange under a grey header? And has it its own icon and a dot in the dock (not Command's)?"; then
	pass "Processing starts dark and has its own place in the dock"
else
	fail "Processing is not dark, or has no place of its own in the dock"
fi
# These three name no window type, so labwc has a rule for each; Command
# (Zutty) needs a GPU, so only a Pi can show its.
if ask "Did Command and Processing each open as a window with its title bar in reach (on a built-in screen: in full screen)?"; then
	pass "Command and Processing open as they should"
else
	fail "Command or Processing does not open as it should"
fi
if ask "Start Thonny from search. Is its window dark, the code area and the Shell too?"; then
	pass "Thonny starts dark in Dark Mode"
else
	fail "Thonny does not start dark in Dark Mode"
fi
if ask "Did Thonny open so too? In it, choose Tools, then Options: is that a smaller window over Thonny? Close Options, then Command, Processing and Thonny, and open Control Centre again."; then
	pass "Thonny opens as it should, and its dialog at its own size"
else
	fail "Thonny does not open as it should, or its dialog does not keep its size"
fi
if ask "Tap the moon again. Is everything light again?"; then
	pass "Dark Mode turns off"
else
	fail "Dark Mode does not turn off"
fi
told=$(appearance)
if [ "$told" = "'default' 'mFruit' mFruit " ]; then
	pass "GTK apps and labwc are told: $told"
else
	fail "GTK apps and labwc are told $told, not 'default' 'mFruit' mFruit"
fi
if ask "Tap the bell (Do Not Disturb): is it crossed out now? Press Escape. Is there a crossed-out bell in the status bar?"; then
	pass "Do Not Disturb shows in the status bar"
else
	fail "Do Not Disturb does not show in the status bar"
fi
if on_pi command -v notify-send >/dev/null; then
	on_pi "notify-send 'Not now' 'Do Not Disturb is on'" >>"$log" 2>&1 || true
	if ask "Did no banner slide in this time?"; then
		pass "Do Not Disturb holds banners back"
	else
		fail "a banner showed with Do Not Disturb on"
	fi
fi
if ask "Open Control Centre again, tap the crossed-out bell and press Escape. Has the crossed-out bell gone from the status bar?"; then
	pass "Do Not Disturb turns off"
else
	fail "Do Not Disturb does not turn off"
fi
on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" --no-pager \
	>"$out/switcher-control-centre-journal.txt" 2>&1 || true
for line in 'from "notify-send": "Hello from mFruit OS" banner' 'switcher: chose' 'control centre: shown in' \
	'appearance: labwc theme' 'no banner (do not disturb)'; do
	if grep -qF "$line" "$out/switcher-control-centre-journal.txt"; then
		pass "the shell logged: $(grep -F "$line" "$out/switcher-control-centre-journal.txt" | tail -1 | sed 's/.*mfruit-shell[^:]*: //')"
	else
		fail "the shell did not log \"$line\""
	fi
done
if grep -qE "did not turn|refused|cannot (write|signal)" "$out/switcher-control-centre-journal.txt"; then
	fail "the shell could not change something: $(grep -E "did not turn|refused|cannot (write|signal)" \
		"$out/switcher-control-centre-journal.txt" | tail -1)"
fi
on_pi systemctl --user unset-environment QT_LOGGING_RULES >>"$log" 2>&1 || true
on_pi systemctl --user restart mfruit-shell.service >>"$log" 2>&1 || true
sleep 3

say "== The screen pulled out and pushed in"
since=$(on_pi date +%s)
if ask "Pull the HDMI cable out of the Pi, wait 5 seconds, push it back in. Did the desktop come back with the status bar and the dock, with no flicker?"; then
	pass "the desktop came back with the screen"
else
	fail "the desktop did not come back as it was"
fi
on_pi journalctl -b --user-unit=mfruit-shell.service --since "@$since" --no-pager >"$out/screen-journal.txt" 2>&1 || true
# video=HDMI-A-1:...D (or e) in cmdline.txt forces the connector on: the
# kernel then calls it connected with the cable out, and labwc and the shell
# see nothing go.
forced=$(on_pi "grep -oE 'video=HDMI-A-[0-9]:[^ ]*[De]( |$)' /proc/cmdline" | head -1)
if [ -n "$forced" ] && ! grep -q "has gone" "$out/screen-journal.txt"; then
	say "SKIP: the screen is forced on ($forced in cmdline.txt), so the shell is not told it went"
elif grep -q "has gone" "$out/screen-journal.txt" && grep -qE "dock on HDMI" "$out/screen-journal.txt"; then
	pass "the shell took its surfaces down with the screen and drew them again: $(grep -cE "(background|status bar|dock) on HDMI" "$out/screen-journal.txt") surfaces"
else
	fail "the shell's journal does not show the screen going and coming back (see screen-journal.txt)"
fi
if grep -q "for placeholder screen" "$out/screen-journal.txt"; then
	fail "the shell drew on Qt's stand-in for no screen"
fi

# The app must be running to see it survive: start it again if it was
# closed. The apps you opened (app-*.scope) count as well.
if [ "$(on_pi systemctl --user is-active mfruit-session-probe.service || true)" != active ]; then
	say "The Gallery was closed: starting it again for this part"
	on_pi systemd-run --user --unit=mfruit-session-probe --collect mfruit-gallery >>"$log" 2>&1 || true
	sleep 5
fi
apps() { on_pi "systemctl --user list-units --type=scope --state=running --no-legend --plain 'app-*' | wc -l"; }
opened=$(apps)
for signal in TERM KILL; do
	# On the Pi in one go, so that SSH's delay is not counted: kill the shell,
	# then wait for systemd to start a new one and for that one to draw its
	# background, status bar and dock again (it logs "background on
	# <output>", "status bar on <output>" and "dock on <output>").
	result=$(on_pi sh -s "$signal" <<'EOF'
ms() { echo $(($(date +%s%N) / 1000000)); }
before=$(systemctl --user show mfruit-shell.service -p MainPID --value)
since=$(date +%s)
start=$(ms)
kill -s "$1" "$before"
now=0 active=- back=-
while [ $(($(ms) - start)) -lt 10000 ]; do
	now=$(systemctl --user show mfruit-shell.service -p MainPID --value)
	if [ "$active" = - ] && [ "$now" != 0 ] && [ "$now" != "$before" ] &&
		[ "$(systemctl --user is-active mfruit-shell.service)" = active ]; then
		active=$(($(ms) - start))
	fi
	if [ "$active" != - ] && [ "$(journalctl _PID="$now" --since "@$since" -o cat --no-pager |
		grep -cE "(background|status bar|dock) on ")" -ge 3 ]; then
		back=$(($(ms) - start))
		break
	fi
	sleep 0.05
done
echo "$before $now $active $back"
EOF
	)
	read -r before now active back <<EOF
$result
EOF
	if [ "${back:--}" != - ] && [ "$back" -lt 3000 ]; then
		pass "after SIG$signal the shell drew its background, status bar and dock again in $back ms (running again after $active ms, PID $before -> $now)"
	else
		fail "after SIG$signal the shell did not draw its background, status bar and dock again within 3 s (running again after ${active:--} ms)"
	fi
	if [ "$(on_pi systemctl --user is-active mfruit-session-probe.service || true)" = active ]; then
		pass "the app survived"
	else
		fail "the app did not survive the shell's SIG$signal"
	fi
	left=$(apps)
	if [ "$left" -ge "$opened" ]; then
		pass "the $opened app(s) opened from the shell are all still running"
	else
		fail "$((opened - left)) of the $opened app(s) opened from the shell went with the shell's SIG$signal"
	fi
	sleep 2
done
if ask "Are the status bar and the dock back, with the Gallery between them and its dot in the dock?"; then
	pass "the status bar and the dock came back over the app"
else
	fail "the status bar and the dock did not come back as they were"
fi
on_pi systemctl --user stop mfruit-session-probe.service >/dev/null 2>&1 || true
# Raspberry Pi OS keeps the journal in memory, where user services log into
# the system journal: journalctl --user finds nothing there.
on_pi journalctl -b --user-unit=mfruit-shell.service --no-pager >"$out/shell-journal.txt" 2>&1 || true

name=$(on_pi hostname)
say "== Shutting down"
# Last, as it ends the SSH connection too: everything is saved by now.
if ask "Last, this turns the Pi off. Open Control Centre, tap Power, then Shut Down, and confirm, and watch the screen until it goes black. Was there NO text and no blinking cursor on the way (the mFruit OS logo may show)?"; then
	pass "nothing but the desktop, the logo and black while shutting down"
else
	fail "text showed while shutting down (or it was not tried)"
fi

say "== Result"
if [ $failed -eq 0 ]; then
	say "PASS: boot -> login screen -> labwc session with the shell, on $name"
else
	say "FAIL: see $log"
fi
exit $failed

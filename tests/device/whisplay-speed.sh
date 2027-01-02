#!/bin/sh
# Measures the screen and the touch of the Whisplay HAT Plus on a Pi: how many
# pictures a second it shows, what they cost, and how often a finger is seen.
# Over SSH, while the person at the Pi is logged in, with its screen on and
# not locked:
#
#   tests/device/whisplay-speed.sh <user>@<address> [touch]
#
# About a minute: a window covers the HAT's screen, and then it is gone. With
# "touch", only the touch is measured: someone moves a finger on the screen.
# It needs no password and leaves nothing on the Pi. The numbers are saved in
# build/out/device/; docs/hardware/whisplay.md has those of our Pi.
set -eu

usage='usage: tests/device/whisplay-speed.sh <user>@<address> [touch]'
host=${1:?$usage}
what=${2:-screen}
top=$(cd "$(dirname "$0")/../.." && pwd)
profile=$top/hardware/profiles/whisplay-hat-plus/hat.conf
log=$top/build/out/device/whisplay-speed-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"

pi() { ssh -o IPQoS=none -o ConnectTimeout=10 "$host" "$@"; }

# The value of $2 in section $1 of the profile.
fact() {
	sed -n "/^\[$1\]/,/^\[/s/^$2=//p" "$profile"
}

case $what in
screen) args="screen $(fact Display Output) $(fact Display Refresh)" ;;
touch) args="touch $(fact Display Output) '$(fact Touch Name)'" ;;
*)
	echo "$usage" >&2
	exit 2
	;;
esac

folder=$(pi 'mktemp -d')
# shellcheck disable=SC2064 # the folder's name is known now
trap "ssh -o IPQoS=none '$host' rm -r '$folder'" EXIT
scp -q -o IPQoS=none "$top/tests/device/whisplay-speed/measure.py" \
	"$top/tests/device/whisplay-speed/Speed.qml" \
	"$top/tests/device/whisplay-speed/Touch.qml" "$host:$folder/"

# shellcheck disable=SC2016 # expands on the Pi
pi 'tr -d "\0" </proc/device-tree/model; echo; uname -r
	dpkg-query -W labwc qml6-module-qtquick mfruitos-whisplay-drivers
	echo "processor: $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_governor)"' | tee "$log"
status=0
pi "python3 $folder/measure.py $args" >"$log.part" 2>&1 || status=$?
tee -a "$log" <"$log.part"
rm "$log.part"
pi 'vcgencmd measure_temp; vcgencmd get_throttled' | tee -a "$log"
echo "Saved in $log"
exit "$status"

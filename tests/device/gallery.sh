#!/bin/sh
# Device test for mfruitos-theme: the Gallery shows every design token and
# component and runs at 60 frames a second on the Pi, scrolling without
# stopping, in light and in dark. Over SSH, as the SSH user, whose screen it draws on:
#
#   tests/device/gallery.sh <user>@<address> [<.deb>]
#
# The .deb, if given, is installed first: sudo on the Pi asks for the
# password of that user, type it when asked. Otherwise mfruitos-theme must be
# installed already.
#
# The Pi shows a Wayland desktop for that user (labwc, as on Raspberry Pi
# OS), and the Gallery opens a window there; or it shows no desktop, and the
# Gallery draws on the whole screen. Connect a 60 Hz screen. Leave the Pi
# alone while it runs, about a minute.
#
# It passes when both runs average 58 frames a second or more, with Qt
# drawing through OpenGL on the GPU, and fewer than 5% of the frames take
# longer than 25 ms. MIN_FPS=<n> sets another limit, for a screen of another
# refresh rate; RUN_SECONDS=<n> the length of each run (20).
#
# The session and the Gallery's pictures are saved in build/out/device/.
set -eu

usage='usage: tests/device/gallery.sh <user>@<address> [<.deb>]'
host=${1:?$usage}
deb=${2:-}
seconds=${RUN_SECONDS:-20}
min_fps=${MIN_FPS:-58}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
out=$top/build/out/device/gallery-$stamp
log=$out/gallery.log
mkdir -p "$out"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ -n "$deb" ]; then
	say "== Installing $deb"
	scp -q "$deb" "$host:$(basename "$deb")"
	run "sudo apt-get install -y ./$(basename "$deb")"
fi

# shellcheck disable=SC2016 # expands on the Pi
if ! version=$(ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-theme' 2>/dev/null); then
	say "FAIL: mfruitos-theme is not installed"
	exit 1
fi
say "PASS: mfruitos-theme $version is installed"

say "== The Gallery, $seconds seconds in light and $seconds in dark"
dir=$(ssh "$host" mktemp -d)
scp -q "$top/tests/device/gallery-pi.sh" "$host:$dir/"
# $dir and $seconds expand here on purpose. The checks read the output.
# shellcheck disable=SC2029
ssh "$host" "sh $dir/gallery-pi.sh $seconds $dir/shots" 2>&1 | tee -a "$log" || true
scp -q "$host:$dir/shots/*.png" "$out/" || say "FAIL: no pictures came back"
# shellcheck disable=SC2029
ssh "$host" "rm -rf $dir"

say "== Frame rate"
python3 - "$log" "$min_fps" <<'EOF' | tee -a "$log"
import json, sys
log, min_fps = sys.argv[1], float(sys.argv[2])
runs = [json.loads(line.split("BENCH ", 1)[1]) for line in open(log) if "BENCH " in line]
if [r["scheme"] for r in runs] != ["light", "dark"]:
    print(f"FAIL: expected a light and a dark run, got {[r.get('scheme') for r in runs]}")
for r in runs:
    detail = (f"{r['fps']} fps over {r['seconds']} s, frame times p50 {r['p50']} / p95 {r['p95']} / "
              f"p99 {r['p99']} / max {r['max']} ms, {r['longPercent']}% over 25 ms, "
              f"{r['width']}x{r['height']}, {r['platform']}, {r['graphicsApi']}")
    ok = r["fps"] >= min_fps and r["graphicsApi"] == "opengl" and r["longPercent"] < 5
    print(f"{'PASS' if ok else 'FAIL'}: {r['scheme']}: {detail}")
EOF

# The Gallery prints a SHOT line for each picture it took: one per section
# in light and in dark (12 with mfruitos-theme 0.1, 32 with 0.2).
expected=$(grep -c 'SHOT .*\.png$' "$log" || true)
shots=$(find "$out" -name '*.png' | wc -l)
if grep -q 'SHOT .* FAILED' "$log"; then
	say "FAIL: the Gallery could not save every picture"
elif [ "$expected" -gt 0 ] && [ "$shots" -eq "$expected" ]; then
	say "PASS: $shots pictures, in $out"
else
	say "FAIL: $shots pictures came back, the Gallery took $expected"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

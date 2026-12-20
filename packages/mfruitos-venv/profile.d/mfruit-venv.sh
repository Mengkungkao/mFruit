# shellcheck shell=sh
# In interactive bash login shells, such as an SSH session or the console,
# make "mfruit-venv DIR" also activate the environment it makes. From
# mfruitos-venv; see mfruit-venv(1). Other shells use the mfruit-venv command.
case $- in
*i*)
	if [ -n "${BASH_VERSION-}" ] && [ -r /usr/share/mfruitos-venv/mfruit-venv.bash ]; then
		# shellcheck disable=SC1091 # installed by the package, not in the repo
		. /usr/share/mfruitos-venv/mfruit-venv.bash
	fi
	;;
esac

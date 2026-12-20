# shellcheck shell=bash
# mfruit-venv as a bash function, so that "mfruit-venv DIR" also activates the
# environment in the shell that types it: a program cannot change the shell
# that runs it. /etc/profile.d/mfruit-venv.sh loads this file in interactive
# bash login shells. The mfruit-venv command does the work; see mfruit-venv(1).

# In POSIX mode bash does not allow "-" in a function name.
if shopt -oq posix; then
	return 0
fi

mfruit-venv() {
	# Help, options and mistakes: the command answers them.
	if [ "$#" -ne 1 ] || [ "${1#-}" != "$1" ]; then
		command mfruit-venv "$@"
		return
	fi
	MFRUIT_VENV_ACTIVATE=1 command mfruit-venv "$1" || return
	# shellcheck disable=SC1091 # the environment's own activate script
	. "$1/bin/activate"
}

#!/bin/sh
# Publish the mFruit OS APT archive on the gh-pages branch, which GitHub Pages
# serves at https://mengkungkao.github.io/mFruit/.
#
#   build/archive/publish.sh export
#       Sign and publish the archive as it is. The first run creates it.
#   build/archive/publish.sh include <file.changes>...
#       Add packages to trixie-testing. Each .changes file must list the
#       source package as well as its binary packages.
#   build/archive/publish.sh promote <source>[/<version>]...
#       Copy source packages, with their binary packages, from trixie-testing
#       to trixie. Without a version, the version in trixie-testing is copied.
#   build/archive/publish.sh imager <os-list.json>
#       Publish the Raspberry Pi Imager list at imager/os-list.json, beside
#       the archive as it is published. It signs nothing, so it needs no key.
#       Every other run keeps the list that is published.
#   build/archive/publish.sh catalogue <catalogue.json>
#       Sign the catalogue of apps (build/catalogue/) and publish it at
#       catalogue/catalogue.json.asc, beside the archive as it is published.
#       Every run but imager signs the published catalogue again, so that the
#       archive and it always have the same key's signature.
#
# The gh-pages branch is the archive's only state. Each run loads the branch
# into a new reprepro database (reprepro checks each file against the indexes
# as it copies it), applies the change and signs the result. Before that it
# checks that the indexes have our signature: whoever can push to the branch
# could otherwise have their packages signed. Then it replaces
# the branch with one new commit that has no parent, so that old packages leave
# the repository instead of piling up in its history. If another run changed
# the branch in the meantime, the push fails and the run starts again from the
# new state.
#
# Environment:
#   MFRUITOS_ARCHIVE_SIGNING_KEY  the signing subkey, armored, as stored in
#                    GitHub. It is imported into a new keyring. Without it,
#                    the key in $GNUPGHOME signs.
#   ARCHIVE_REMOTE   git remote to fetch from and push to (default: origin)
#   ARCHIVE_BRANCH   branch to publish (default: gh-pages)
#   ARCHIVE_PUSH     0 to build the archive without pushing it (default: 1)
#   ARCHIVE_OUT      directory to copy the new archive to (optional)
#   ARCHIVE_KEYS     directory of armored public keys that systems trust
#                    (default: packages/mfruitos-keyring/keys). Each run checks
#                    that they accept the new signatures. Tests change it.
#   ARCHIVE_TRUST_COMMIT  the full ID of a commit of the branch that is loaded
#                    without a signature that counts, because you know what is
#                    in it. Only for a stolen key: see docs/security/keys.md.
#   GITHUB_TOKEN     a token that can push to the repository. The workflows
#                    pass the job's own: the build container does not see the
#                    credentials that actions/checkout stored.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
keys=${ARCHIVE_KEYS:-$top/packages/mfruitos-keyring/keys}
remote=${ARCHIVE_REMOTE:-origin}
branch=${ARCHIVE_BRANCH:-gh-pages}
push=${ARCHIVE_PUSH:-1}
trust_commit=${ARCHIVE_TRUST_COMMIT:-}
testing=trixie-testing
stable=trixie

die() {
	echo "publish.sh: $*" >&2
	exit 1
}

usage() {
	sed -n '2,/^$/s/^# \{0,1\}//p' "$0" >&2
	exit 2
}

# A source package name with an optional version: the form of a release tag.
check_name() {
	case $1 in
		mfruitos-*) ;;
		*) die "not an mFruit OS source package: $1" ;;
	esac
	case $1 in
		*[!a-z0-9.+~:/-]* | */*/*) die "not a package name or name/version: $1" ;;
	esac
}

# When a catalogue was made, or nothing if it is none.
made() {
	python3 -I -c 'import json, re, sys
c = json.load(open(sys.argv[1]))
if c["format"] == 1 and isinstance(c["apps"], list) and re.fullmatch(r"[0-9TZ:-]{20}", c["made"]):
    print(c["made"])' "$1" 2>/dev/null || true
}

[ $# -ge 1 ] || usage
command=$1
shift
case $command in
	export)
		[ $# -eq 0 ] || usage
		;;
	include)
		[ $# -ge 1 ] || usage
		changes=
		for file in "$@"; do
			[ -f "$file" ] || die "$file not found"
			grep -q '\.dsc$' "$file" ||
				die "$file has no source package: publish the source with every binary"
			changes="$changes $(cd "$(dirname "$file")" && pwd)/$(basename "$file")"
		done
		;;
	promote)
		[ $# -ge 1 ] || usage
		for name in "$@"; do
			check_name "$name"
		done
		names="$*"
		;;
	imager)
		[ $# -eq 1 ] || usage
		[ -f "$1" ] || die "$1 not found"
		os_list=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
		python3 "$top/build/imager/os-list.py" check "$os_list" >/dev/null ||
			die "$1 is not a list Imager can use"
		;;
	catalogue)
		[ $# -eq 1 ] || usage
		[ -f "$1" ] || die "$1 not found"
		new_catalogue=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
		[ -n "$(made "$new_catalogue")" ] || die "$1 is not a catalogue"
		;;
	*)
		usage
		;;
esac

work=$(mktemp -d)
cleanup() {
	if [ -n "${own_gnupghome:-}" ]; then
		gpgconf --kill gpg-agent 2>/dev/null || true
	fi
	if [ -n "${fetched:-}" ]; then
		git --git-dir="$git_dir" update-ref -d "$fetched" 2>/dev/null || true
	fi
	rm -rf "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if [ -n "${MFRUITOS_ARCHIVE_SIGNING_KEY:-}" ]; then
	own_gnupghome=1
	GNUPGHOME=$work/gnupg
	export GNUPGHOME
	mkdir -m 700 "$GNUPGHOME"
	printf '%s\n' "$MFRUITOS_ARCHIVE_SIGNING_KEY" | gpg --batch --quiet --import 2>/dev/null ||
		die "MFRUITOS_ARCHIVE_SIGNING_KEY is not an OpenPGP key"
	unset MFRUITOS_ARCHIVE_SIGNING_KEY
fi
if [ -n "${GITHUB_TOKEN:-}" ]; then
	# Sent to github.com only, in the environment rather than on a command line.
	GIT_CONFIG_COUNT=1
	GIT_CONFIG_KEY_0=http.https://github.com/.extraheader
	GIT_CONFIG_VALUE_0="AUTHORIZATION: basic $(printf 'x-access-token:%s' "$GITHUB_TOKEN" | base64 -w 0)"
	export GIT_CONFIG_COUNT GIT_CONFIG_KEY_0 GIT_CONFIG_VALUE_0
	unset GITHUB_TOKEN
fi
if [ "$command" != imager ]; then
	echo "mFruit OS signing test" |
		gpg --batch --quiet --pinentry-mode error --clearsign >/dev/null 2>&1 ||
		die "no key in the keyring can sign without a passphrase"
fi

# The keyring that systems trust: the one in mfruitos-keyring.
trusted=$work/trusted.pgp
sh "$top/packages/mfruitos-keyring/debian/dearmor.sh" "$keys"/*.asc >"$trusted"

git_dir=$(git -C "$top" rev-parse --absolute-git-dir)
source_commit=$(git -C "$top" rev-parse --short HEAD)
# A ref of this run's own, for the published branch.
fetched=refs/mfruitos-archive/published-$$

codenames() {
	sed -n 's/^Codename: //p' "$here/conf/distributions"
}

# Fetch the published archive into $old. Sets $old_commit, empty if the
# branch does not exist yet.
fetch() {
	old=$work/old
	rm -rf "$old"
	mkdir "$old"
	old_commit=
	status=0
	git --git-dir="$git_dir" ls-remote --exit-code --heads "$remote" "$branch" >/dev/null || status=$?
	case $status in
		0)
			git --git-dir="$git_dir" fetch --quiet --no-tags "$remote" \
				"+refs/heads/$branch:$fetched"
			old_commit=$(git --git-dir="$git_dir" rev-parse "$fetched")
			# A link would be followed, out of the archive.
			git --git-dir="$git_dir" ls-tree -r "$old_commit" >"$work/files"
			if grep -v '^100' "$work/files" >&2; then
				die "$branch has something that is not a plain file"
			fi
			git --git-dir="$git_dir" archive "$old_commit" | tar -x -C "$old"
			;;
		2)
			echo "publish.sh: $remote has no $branch branch yet: starting an empty archive"
			;;
		*)
			die "cannot read $branch from $remote"
			;;
	esac
}

# Write what $1, an InRelease file, says to $2, if a key that systems trust
# signed it. gpgv alone also accepts a key that has expired or was revoked.
signed_text() {
	rm -f "$2"
	gpgv --status-fd 3 --keyring "$trusted" --output "$2" "$1" 3>"$work/status" 2>/dev/null &&
		grep -q '^\[GNUPG:\] GOODSIG ' "$work/status" &&
		! grep -qE '^\[GNUPG:\] (BADSIG|ERRSIG|EXPSIG|EXPKEYSIG|REVKEYSIG) ' "$work/status"
}

# Check that each suite in $old has our signature, and leave only what was
# signed as its Release file, which is all that reprepro then reads.
check_published() {
	if [ -n "$trust_commit" ]; then
		[ "$old_commit" = "$trust_commit" ] ||
			die "$branch is at ${old_commit:-no commit}, not at ARCHIVE_TRUST_COMMIT"
		echo "publish.sh: $old_commit is loaded without checking its signature (ARCHIVE_TRUST_COMMIT)"
		return
	fi
	for codename in $(codenames); do
		dir=$old/dists/$codename
		[ -e "$dir" ] || continue
		signed_text "$dir/InRelease" "$work/Release" ||
			die "dists/$codename/InRelease on $branch ($old_commit) is not signed by a key in $keys:" \
				"its packages may be somebody else's. See build/archive/README.md"
		name=$(sed -n 's/^Codename: //p' "$work/Release")
		[ "$name" = "$codename" ] ||
			die "dists/$codename/InRelease on $branch ($old_commit) is the signed index of $name"
		mv "$work/Release" "$dir/Release"
	done
}

reprepro_() {
	reprepro --basedir "$repo" --outdir "$site" --export=silent-never "$@"
}

# Print the version of a source package in a suite, or nothing.
version_in() {
	reprepro_ -T dsc list "$1" "$2" | sed -n "s/^$1|main|source: $2 //p"
}

# Load $old into a new reprepro database, apply the change, and write the
# signed archive to $site.
build_archive() {
	check_published
	repo=$work/reprepro
	rm -rf "$repo"
	mkdir -p "$repo/conf"

	# Each suite that is already published is updated from the copy in $old.
	awk -v old="$old" '
		{ print }
		/^Codename: / {
			release = old "/dists/" $2 "/Release"
			if ((getline line < release) > 0) print "Update: published"
			close(release)
		}
	' "$here/conf/distributions" >"$repo/conf/distributions"
	# check_published has checked the signature.
	cat >"$repo/conf/updates" <<-EOF
		Name: published
		Method: file:$old
		GetInRelease: no
		VerifyRelease: blindtrust
	EOF
	if grep -q '^Update: ' "$repo/conf/distributions"; then
		reprepro_ update
	fi

	case $command in
		include)
			for file in $changes; do
				reprepro_ --ignore=wrongdistribution include "$testing" "$file"
				source=$(sed -n 's/^Source: //p' "$file")
				version=$(sed -n 's/^Version: //p' "$file")
				[ "$(version_in "$testing" "$source")" = "$version" ] ||
					die "$source $version did not reach $testing; is a newer version there?"
				message="$message include $source $version in $testing;"
			done
			;;
		promote)
			for name in $names; do
				source=${name%%/*}
				version=${name#"$source"}
				version=${version#/}
				[ -n "$version" ] || version=$(version_in "$testing" "$source")
				[ -n "$version" ] || die "$source is not in $testing"
				# shellcheck disable=SC2086 # no version means no argument
				reprepro_ copysrc "$stable" "$testing" "$source" $version
				[ "$(version_in "$stable" "$source")" = "$version" ] ||
					die "$source $version is not in $testing, or $stable has a newer version"
				message="$message promote $source $version to $stable;"
			done
			;;
	esac

	reprepro --basedir "$repo" --outdir "$site" export

	sh "$top/packages/mfruitos-keyring/debian/dearmor.sh" "$keys"/*.asc \
		>"$site/mfruitos-archive-keyring.pgp"
	cat "$keys"/*.asc >"$site/mfruitos-archive.asc"
}

# Put the catalogue of apps into $site, signed in one file as InRelease is: it
# can never be served with the signature of another one.
add_catalogue() {
	published=$old/catalogue/catalogue.json.asc
	signed=$site/catalogue/catalogue.json.asc
	text=$work/catalogue.json
	rm -f "$text"
	if [ -f "$published" ]; then
		# In a commit that the owner vouches for, an old key's is read too.
		signed_text "$published" "$text" ||
			{ [ -n "$trust_commit" ] && [ "$old_commit" = "$trust_commit" ] && [ -f "$text" ] && [ -n "$(made "$text")" ]; } ||
			die "the published catalogue is not signed by a key in $keys"
	fi
	if [ "$command" = catalogue ]; then
		if [ -f "$text" ] && [ "$(made "$text" | tr -dc 0-9)" -gt "$(made "$new_catalogue" | tr -dc 0-9)" ]; then
			die "the published catalogue is newer than $new_catalogue"
		fi
		cp "$new_catalogue" "$text"
		message="$message publish the catalogue of $(made "$text");"
	fi
	[ -f "$text" ] || return 0
	mkdir -p "$site/catalogue"
	rm -f "$signed"
	gpg --batch --quiet --pinentry-mode error --clearsign --output "$signed" "$text"
}

# Write the new site to $site: the archive, the pages, the Imager list and the
# catalogue of apps.
build() {
	site=$work/site
	rm -rf "$site"
	mkdir -p "$site"
	if [ "$command" = imager ] || [ "$command" = catalogue ]; then
		# The archive is copied as it is, signatures and all.
		[ -n "$old_commit" ] || die "$remote has no $branch branch yet: publish the archive first"
		cp -a "$old/." "$site/"
	else
		build_archive
	fi
	cp -R "$here/site/." "$site/"
	: >"$site/.nojekyll"
	# The Imager list is not part of the signed archive: it is carried over
	# from the published branch, or replaced by the imager command.
	if [ "$command" = imager ]; then
		cp "$os_list" "$site/imager/os-list.json"
		message="$message publish the Imager list;"
	elif [ -f "$old/imager/os-list.json" ]; then
		cp "$old/imager/os-list.json" "$site/imager/os-list.json"
	fi
	[ "$command" = imager ] || add_catalogue

	for codename in $(codenames); do
		gpgv --keyring "$trusted" "$site/dists/$codename/InRelease" 2>/dev/null ||
			die "dists/$codename/InRelease is not signed by a key in $keys: devices would reject it"
	done
	python3 "$here/check-archive.py" --keyring "$trusted" "$site"
}

# Replace the branch with one commit that holds $site. Fails if the branch
# moved since fetch().
commit_and_push() {
	index=$work/index
	rm -f "$index"
	(
		cd "$site"
		GIT_DIR=$git_dir GIT_INDEX_FILE=$index git add --all --force .
	)
	tree=$(GIT_DIR=$git_dir GIT_INDEX_FILE=$index git write-tree)
	new_commit=$(
		printf 'Archive:%s\n\nBuilt from %s.\n' "$message" "$source_commit" |
			GIT_AUTHOR_NAME="github-actions[bot]" \
				GIT_AUTHOR_EMAIL="41898282+github-actions[bot]@users.noreply.github.com" \
				GIT_COMMITTER_NAME="github-actions[bot]" \
				GIT_COMMITTER_EMAIL="41898282+github-actions[bot]@users.noreply.github.com" \
				git --git-dir="$git_dir" commit-tree "$tree"
	)
	git --git-dir="$git_dir" push --quiet --force-with-lease="refs/heads/$branch:$old_commit" \
		"$remote" "$new_commit:refs/heads/$branch"
}

attempt=1
while :; do
	message=
	[ "$command" != export ] || message=" sign again"
	fetch
	build
	if [ "$push" = 0 ]; then
		echo "publish.sh: built the archive; not pushed (ARCHIVE_PUSH=0)"
		break
	fi
	if commit_and_push; then
		echo "publish.sh: pushed $branch:$message"
		echo "publish.sh: $branch is now at $new_commit"
		break
	fi
	[ "$attempt" -lt 5 ] || die "could not push $branch after $attempt attempts"
	echo "publish.sh: $branch changed while this run worked; starting again" >&2
	sleep $((attempt * 10))
	attempt=$((attempt + 1))
done

if [ -n "${ARCHIVE_OUT:-}" ]; then
	mkdir -p "$ARCHIVE_OUT"
	cp -a "$site/." "$ARCHIVE_OUT/"
fi

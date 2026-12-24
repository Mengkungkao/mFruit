#!/bin/sh
# Checks the repository settings of docs/security/repository.md on GitHub,
# through the GitHub CLI logged in as the owner (`gh auth status`). Reads
# only, unless --push is given:
#
#   tests/github/check-repository.sh
#   tests/github/check-repository.sh --push git@github.com:Mengkungkao/mFruit.git
#
# --push REMOTE then tries a direct push of an empty commit to main, which
# the ruleset must refuse. It runs from a clone of the repository, and only
# when GitHub reports a pull request rule on main, so that the commit cannot
# land. The passkey on the owner's account is not visible to the API: check
# it by hand.
#
# Exits 1 if any check fails. MFRUITOS_REPO names another repository.
set -eu

REPO=${MFRUITOS_REPO:-Mengkungkao/mFruit}
OWNER=${REPO%%/*}
ENVIRONMENT=archive
CHECK="Build and test (arm64)"

remote=
case ${1-} in
    --push) remote=${2:?--push needs a remote, such as git@github.com:$REPO.git} ;;
    "") ;;
    *) echo "usage: $0 [--push REMOTE]" >&2; exit 2 ;;
esac

failures=0
ok() { printf 'ok    %s\n' "$1"; }
fail() { printf 'FAIL  %s\n' "$1"; failures=$((failures + 1)); }

# api PATH JQ: one value from the REST API, or "(error)".
api() {
    gh api "repos/$REPO$1" --jq "$2" 2>/dev/null || echo "(error)"
}

# expect DESCRIPTION VALUE WANTED
expect() {
    if [ "$2" = "$3" ]; then ok "$1"; else fail "$1: is '$2', should be '$3'"; fi
}

echo "== Ruleset on main"
rules=$(api /rules/branches/main '[.[].type] | unique | join(" ")')
for kind in pull_request required_status_checks non_fast_forward deletion; do
    case " $rules " in
        *" $kind "*) ok "main has the $kind rule" ;;
        *) fail "main has no $kind rule (rules: ${rules:-none})" ;;
    esac
done
expect "a pull request needs no other person's approval" \
    "$(api /rules/branches/main '[.[] | select(.type == "pull_request") | .parameters.required_approving_review_count] | max')" 0
expect "CI ($CHECK) must pass before a merge" \
    "$(api /rules/branches/main "any(.[] | select(.type == \"required_status_checks\") | .parameters.required_status_checks[]; .context == \"$CHECK\")")" true
for id in $(api /rules/branches/main '[.[].ruleset_id] | unique | .[]'); do
    expect "nobody can bypass ruleset $id" \
        "$(api "/rulesets/$id" 'if has("bypass_actors") then .bypass_actors | length else "hidden" end')" 0
done

echo "== Secret scanning"
expect "secret scanning" "$(api "" .security_and_analysis.secret_scanning.status)" enabled
expect "push protection" "$(api "" .security_and_analysis.secret_scanning_push_protection.status)" enabled

echo "== The $ENVIRONMENT environment"
reviewers=$(api "/environments/$ENVIRONMENT" '[.protection_rules[] | select(.type == "required_reviewers") | .reviewers[].reviewer.login] | join(" ")')
case " $reviewers " in
    *" $OWNER "*) ok "$OWNER approves each run that uses the signing key" ;;
    *) fail "$OWNER is not a required reviewer (reviewers: ${reviewers:-none})" ;;
esac
expect "the person who started a run can approve it" \
    "$(api "/environments/$ENVIRONMENT" '[.protection_rules[] | select(.type == "required_reviewers") | .prevent_self_review] | first')" false
expect "administrators cannot skip the approval" \
    "$(api "/environments/$ENVIRONMENT" .can_admins_bypass)" false
expect "only main and the package tags deploy" \
    "$(api "/environments/$ENVIRONMENT/deployment-branch-policies" '[.branch_policies[] | "\(.type):\(.name)"] | sort | join(" ")')" \
    "branch:main tag:mfruitos-*/*"

echo "== GitHub Actions"
expect "Actions must be pinned to a full commit SHA" "$(api /actions/permissions .sha_pinning_required)" true
expect "the workflow token reads only, unless a workflow asks for more" \
    "$(api /actions/permissions/workflow .default_workflow_permissions)" read
# GitHub's own Pages workflow publishes the archive; the pinning rule must
# not stop it.
expect "the latest GitHub Pages build of the archive worked" "$(api /pages/builds/latest .status)" built

echo "== By hand"
echo "?     a passkey or security key on $OWNER's GitHub account (Settings > Password and authentication)"

if [ -n "$remote" ]; then
    echo "== A direct push to main"
    case " $rules " in
        *" pull_request "*)
            git fetch -q "$remote" main
            commit=$(git commit-tree -p FETCH_HEAD -m "Test: a direct push to main must be refused" "FETCH_HEAD^{tree}")
            if output=$(git push "$remote" "$commit:refs/heads/main" 2>&1); then
                fail "a direct push to main went through: main is now the empty commit $commit"
            else
                case $output in
                    *GH013*) ok "a direct push to main is refused" ;;
                    *) fail "the push failed, but not because of the ruleset" ;;
                esac
            fi
            printf '%s\n' "$output" | sed 's/^/      /'
            ;;
        *) fail "push not tried: with no pull request rule on main it would land" ;;
    esac
fi

if [ "$failures" -gt 0 ]; then
    echo "$failures check(s) failed. See docs/security/repository.md."
    exit 1
fi
echo "All checks passed."

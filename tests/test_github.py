"""Checks on the GitHub side of the repository: workflows and the ruleset.

Every GitHub Action a workflow uses must be pinned to a full commit SHA. A tag
such as v6 is a pointer that whoever controls the Action's repository can move
to other code, which would then run in our workflows, next to the archive's
signing key. A commit SHA cannot be moved. The comment after the SHA names the
release it was taken from, so that a person can see which version it is.

.github/rulesets/main.json is the ruleset for main that the owner imports
(docs/security/repository.md). It must refuse direct pushes from everyone, the
owner included, and must not wait for a second person's approval, which a
project with one maintainer never gets.
"""

import json
import re
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
GITHUB = REPO / ".github"
RULESET = GITHUB / "rulesets" / "main.json"

# The GitHub App that reports the checks of GitHub Actions.
GITHUB_ACTIONS_APP = 15368

USES = re.compile(
    r"""^\s*(?:-\s+)?uses:\s*(?P<quote>['"]?)(?P<ref>[^\s'"#]+)(?P=quote)\s*(?:\#\s*(?P<comment>.*?))?\s*$"""
)
ACTION_AT_COMMIT = re.compile(r"^[\w.-]+/[\w.-]+(?:/[^@\s]+)?@(?P<sha>[0-9a-f]{40})$")
DOCKER_AT_DIGEST = re.compile(r"^docker://[^@\s]+@sha256:[0-9a-f]{64}$")
RELEASE = re.compile(r"^v\d+(?:\.\d+)*$")


def workflow_files():
    """The workflows and any composite Actions kept under .github/."""
    return sorted(GITHUB.rglob("*.yml")) + sorted(GITHUB.rglob("*.yaml"))


def uses(text):
    """(line number, reference, comment) for each `uses:` in a workflow."""
    for number, line in enumerate(text.splitlines(), 1):
        match = USES.match(line)
        if match:
            yield number, match["ref"], match["comment"] or ""


def unpinned(text):
    """What is wrong with each `uses:` that is not pinned, as messages."""
    problems = []
    for number, ref, comment in uses(text):
        if ref.startswith("./"):
            continue  # an Action or a workflow in this repository
        if DOCKER_AT_DIGEST.match(ref):
            continue
        if not ACTION_AT_COMMIT.match(ref):
            problems.append(f"line {number}: {ref} is not pinned to a full commit SHA")
        elif not RELEASE.match(comment):
            problems.append(f"line {number}: {ref} needs a comment naming its release, as '# v6.1.0'")
    return problems


def test_workflows_are_found():
    names = {path.name for path in workflow_files()}
    assert {"ci.yml", "image.yml", "publish.yml", "promote.yml", "release.yml", "resign.yml"} <= names


@pytest.mark.parametrize("path", workflow_files(), ids=lambda path: str(path.relative_to(REPO)))
def test_every_action_is_pinned_to_a_commit(path):
    assert unpinned(path.read_text()) == []


def test_each_action_is_pinned_to_one_commit_everywhere():
    pins = {}
    for path in workflow_files():
        for _, ref, comment in uses(path.read_text()):
            match = ACTION_AT_COMMIT.match(ref)
            if match:
                action = ref.split("@")[0]
                pins.setdefault(action, set()).add((match["sha"], comment))
    assert pins, "no pinned Action found"
    assert {action: pin for action, pin in pins.items() if len(pin) > 1} == {}


SHA = "d23441a48e516b6c34aea4fa41551a30e30af803"


@pytest.mark.parametrize(
    "line",
    [
        "      - uses: actions/checkout@v6",
        "        uses: actions/cache@v6.1.0",
        "      - uses: actions/checkout@main",
        f"      - uses: actions/checkout@{SHA[:12]} # v6.1.0",
        f"      - uses: actions/checkout@{SHA}",
        f"      - uses: actions/checkout@{SHA} # latest",
        "      - uses: 'actions/checkout@v6'",
        "    uses: octo-org/workflows/.github/workflows/build.yml@main",
        "      - uses: docker://debian:trixie",
    ],
)
def test_a_tag_or_a_branch_is_refused(line):
    assert len(unpinned(f"steps:\n{line}\n")) == 1


@pytest.mark.parametrize(
    "line",
    [
        f"      - uses: actions/checkout@{SHA} # v6.1.0",
        f"        uses: \"actions/checkout@{SHA}\"  # v6",
        f"    uses: octo-org/workflows/.github/workflows/build.yml@{SHA} # v2.0.0",
        "      - uses: ./.github/actions/setup",
        "      - uses: docker://debian@sha256:" + "a" * 64,
        "      - run: echo uses: actions/checkout@v6",
    ],
)
def test_a_commit_or_a_local_action_is_accepted(line):
    assert unpinned(f"steps:\n{line}\n") == []


def pull_request_job_names():
    """Names of the jobs of the workflows that every pull request runs.

    A workflow with a `paths` or `branches` filter under `pull_request` does
    not run for every pull request, and a check that never reports blocks
    the merge, so those do not count.
    """
    names = set()
    for path in workflow_files():
        lines = path.read_text().splitlines()
        for index, line in enumerate(lines):
            if line == "  pull_request:":
                following = lines[index + 1] if index + 1 < len(lines) else ""
                if not following.startswith("    "):
                    break
        else:
            continue
        in_jobs = False
        for line in lines:
            if not line.startswith(" ") and line.strip():
                in_jobs = line == "jobs:"
            elif in_jobs and line.startswith("    name: "):
                names.add(line.removeprefix("    name: ").strip())
    return names


@pytest.fixture(scope="module")
def ruleset():
    return json.loads(RULESET.read_text())


def rule(ruleset, kind):
    found = [rule for rule in ruleset["rules"] if rule["type"] == kind]
    assert len(found) == 1, f"one {kind} rule"
    return found[0]


def test_ruleset_is_active_on_the_default_branch(ruleset):
    assert ruleset["target"] == "branch"
    assert ruleset["enforcement"] == "active"
    assert ruleset["conditions"]["ref_name"]["include"] == ["~DEFAULT_BRANCH"]


def test_nobody_bypasses_the_ruleset(ruleset):
    # With the owner in the bypass list, the owner's direct pushes, and those
    # of anything holding the owner's token, would go through.
    assert ruleset["bypass_actors"] == []


def test_no_force_push_and_no_deletion(ruleset):
    rule(ruleset, "non_fast_forward")
    rule(ruleset, "deletion")


def test_a_pull_request_needs_no_second_person(ruleset):
    parameters = rule(ruleset, "pull_request")["parameters"]
    assert parameters["required_approving_review_count"] == 0
    assert parameters["require_code_owner_review"] is False
    assert parameters["require_last_push_approval"] is False


def test_the_required_checks_are_ci_jobs_that_every_pull_request_runs(ruleset):
    checks = rule(ruleset, "required_status_checks")["parameters"]["required_status_checks"]
    assert checks, "at least one required check"
    jobs = pull_request_job_names()
    assert "Build and test (arm64)" in jobs
    for check in checks:
        assert check["context"] in jobs
        assert check["integration_id"] == GITHUB_ACTIONS_APP

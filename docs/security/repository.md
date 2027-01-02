# Repository protection

Whatever reaches `main` can be released, and whatever the publishing
workflows build is signed with the archive key and installed, as root, on
every mFruit OS system. This page is the owner's checklist for the GitHub
settings that guard that path:

- only code that went through a pull request and passed CI reaches `main`;
- no password, token or private key is pushed by mistake;
- the archive's signing key is used only after the owner says yes;
- the Actions that workflows run cannot be swapped for other code.

mFruit OS has one maintainer, so nothing here waits for a second person. A
rule that needs another person's approval would lock the owner out of `main`.

The owner clicks the settings in GitHub. Then
`tests/github/check-repository.sh` reads them back through the GitHub CLI and
says what is missing:

```sh
tests/github/check-repository.sh                                            # reads only
tests/github/check-repository.sh --push git@github.com:Mengkungkao/mFruit.git  # and tries a direct push to main
```

`--push` makes an empty commit on top of `main` and pushes it straight to
`main`. The ruleset must refuse it. The script tries the push only when GitHub
reports a pull request rule on `main`, so the commit cannot land.

## Checklist

- [ ] 1. A passkey or a security key on the owner's GitHub account
- [ ] 2. The ruleset on `main`
- [ ] 3. Secret scanning with push protection
- [ ] 4. Owner approval for the `archive` environment
- [ ] 5. Actions pinned to a commit
- [ ] 6. `tests/github/check-repository.sh --push ...` prints `All checks passed.`

## 1. A passkey or a security key on your GitHub account

The account owns the repository: whoever signs in as you can undo every
setting below. A passkey or a hardware security key cannot be phished the
way a password and a one-time code can.

1. On GitHub, click your picture, then **Settings** > **Password and
   authentication**.
2. **Two-factor authentication** must be on. If SMS is one of the methods,
   add another and remove SMS.
3. Under **Passkeys**, click **Add a passkey** and follow your phone, computer
   or hardware key (a YubiKey, for example). A hardware key can also go under
   **Two-factor methods** > **Security keys** > **Register new security key**.
4. Keep the recovery codes in your password manager, not on the computer you
   use every day.
5. Remove what you no longer use: **SSH and GPG keys**, **Developer settings**
   > **Personal access tokens**, and **Applications** > **Authorized OAuth
   Apps**.

The API cannot see passkeys, so the script asks you to check this one by hand.

A passkey protects signing in, not the tokens and SSH keys already on your
computers. A computer logged in with the GitHub CLI, or one where a coding
agent works, can still do what its token allows: push branches and tags,
start workflows, approve deployments. With the ruleset below it can no longer
change `main` without a pull request and green CI.

## 2. The ruleset on `main`

The ruleset is in the repository: [.github/rulesets/main.json](../../.github/rulesets/main.json).
Import it rather than typing it, so that the names match.

1. Open the file on GitHub and click **Download raw file**.
2. In the repository, go to **Settings** > **Rules** > **Rulesets**.
3. Click **New ruleset** > **Import a ruleset** and choose the file.
4. Check what GitHub shows, then click **Create**:

   | Setting | Value |
   |---|---|
   | Ruleset name | `main` |
   | Enforcement status | Active |
   | Bypass list | empty: nobody, not even you |
   | Target branches | Default branch |
   | Restrict deletions | on |
   | Block force pushes | on |
   | Require a pull request before merging | on, **Required approvals: 0**, everything under it off |
   | Require status checks to pass | on, with `Build and test (arm64)` from GitHub Actions |

   Leave every other rule off.

To type it by hand instead: **New ruleset** > **New branch ruleset**, then
the values in the table. For the status check, click **Add checks**, type
`Build and test`, and pick the one from GitHub Actions.

Do not:

- set **Required approvals** above 0, or turn on **Require review from Code
  Owners** or **Require approval of the most recent reviewable push**. Each
  waits for a second person, and you cannot approve your own pull request;
- add yourself or a role to the bypass list. Your direct pushes would then go
  through, and so would those of anything holding your token.

What changes for you:

- Every change to `main` goes through a pull request. **Merge** stays grey
  until CI passes.
- Release tags (`mfruitos-*/*` and `v*`) are not affected: tag a commit that is
  already on `main`, as before.
- That check is CI's last job, which passes only when every job before it has.
  A new job goes into its `needs:` and its comparison; `tests/test_packages_part.py`
  checks both.
- If the CI job is renamed (its `name:` in `.github/workflows/ci.yml`), change
  the required check in the live ruleset in the same pull request. Otherwise no
  pull request can be merged. `tests/test_github.py` checks the file in the
  repository, not the live ruleset.
- If CI fails for a reason outside the repository (a mirror is down), fix it
  in a pull request or run CI again. As a last resort, set the ruleset's
  **Enforcement status** to **Disabled**, merge, and set it back to
  **Active** at once.

## 3. Secret scanning with push protection

GitHub scans every push for known kinds of secret (tokens, private keys,
cloud credentials) and refuses a push that contains one. It also scans the
whole history once, and lists what it finds under **Security** > **Secret
scanning**.

1. Go to **Settings** > **Advanced Security** (on older pages: **Code
   security**).
2. Under **Secret Protection**, click **Enable**.
3. Under **Push protection**, click **Enable**.

If a push is refused, take the secret out of the commit (`git commit --amend`,
or `git rebase -i` for an older commit) and treat the secret as leaked: revoke
it and make a new one. Allow the push only if the value is not a real secret,
such as a test value. If it is the archive signing key, follow "The CI copy has
leaked" in [keys.md](keys.md).

## 4. Owner approval for the `archive` environment

The `archive` environment holds the CI copy of the signing key
(`MFRUITOS_ARCHIVE_SIGNING_KEY`, see [keys.md](keys.md)). Only `main` and the
tags `mfruitos-*/*` can use it. With this setting, a run also waits for you
before it signs anything.

1. Go to **Settings** > **Environments** > **archive**.
2. Tick **Required reviewers** and add yourself.
3. Leave **Prevent self-review** off. You start the runs, so you must be
   allowed to approve them; with it on, nobody could.
4. Untick **Allow administrators to bypass configured protection rules**.
5. Click **Save protection rules**.
6. Under **Deployment branches and tags**, keep **Selected branches and
   tags** with `main` and `mfruitos-*/*`.

From then on, **Publish package**, **Promote to stable** and **Sign the
archive again** stop before the job that signs and show **Review
deployments**. Check that the run is one you started, for the tag or the
packages you meant, then click **Approve and deploy**. GitHub also sends a
notification. A run that nobody approves fails after 30 days.

This stops a run that you did not start, from a tag or a workflow change you
did not make, from signing without your knowledge. It does not stop someone
who holds your token, because a token can approve too: keep tokens few, and
remove those you do not use (step 1).

## 5. Actions pinned to a commit

A workflow step such as `uses: actions/checkout@v6` runs whatever code the
tag `v6` points to when the run starts. Whoever controls that Action's
repository can move the tag, and the new code then runs in our workflows, in
the jobs that hold the signing key. A full commit SHA cannot be moved.

Done in the repository: every `uses:` names a full commit SHA, followed by the
release it came from:

```yaml
- uses: actions/checkout@d23441a48e516b6c34aea4fa41551a30e30af803 # v6.1.0
```

`tests/test_github.py` fails CI if a workflow uses an Action by tag or branch,
or the same Action at two different commits.

Then make GitHub refuse it as well. Do this after the pull request that pins
the Actions is merged:

1. Go to **Settings** > **Actions** > **General**.
2. Under **Actions permissions**, tick **Require actions to be pinned to a
   full-length commit SHA**, and click **Save**.
3. Under **Workflow permissions**, keep **Read repository contents and
   packages permissions**, and keep **Allow GitHub Actions to create and
   approve pull requests** unticked.
4. Check that GitHub Pages still publishes the archive with the setting on:

   ```sh
   gh api -X POST repos/Mengkungkao/mFruit/pages/builds
   sleep 60; gh api repos/Mengkungkao/mFruit/pages/builds/latest --jq .status
   ```

   It must print `built`. If it prints `errored`, untick the setting and note
   it in [STATUS.md](../STATUS.md): the pins in the repository still hold.

A branch made before the pins (an open pull request, for example) fails at
"Set up job" until `main` is merged into it.

### Moving to a newer release of an Action

1. Read the release notes and the changes between the two releases.
2. Find the release's commit, for example:
   `gh api repos/actions/checkout/commits/v6.2.0 --jq .sha`
3. Replace the SHA and the comment in every workflow that uses the Action.
4. Open a pull request; CI runs with the new commit.

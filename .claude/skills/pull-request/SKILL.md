---
name: pull-request
description: Takes a finished branch through checks, a fresh review, agreement, the pull request and the merge. Use whenever work is ready to go up, or when asked to open, update or merge a pull request.
---

# From branch to merged

## 1. Is it ready?

- The branch does one thing and is up to date with `main`.
- `task check` passes. So do `task build` and `task e2e` if a player could notice
  the change.
- You read the whole diff yourself, as if someone else wrote it.
- Nothing private is in it, and no media: `task public:check`.

## 2. A fresh review

Start a **new** `reviewer` agent. Give it the branch, what the change is for, and
where to find the requirements. Media isn't in the diff, so for anything visual add
screenshots from the game and say where the new files are. Don't tell it what you are proud of or worried
about, or what to conclude.

It reports only errors and strong warnings. For each one, either:

- **fix it**, with a test where one makes sense, or
- **explain why it isn't a problem**, with evidence.

Leave anything smaller alone.

## 3. Agree

Continue the same reviewer with your fixes and answers until it says **Approve** and
you agree too. Don't give in just to be done, and don't talk it into approving.
If you change the code after that, let it see the change.

Still apart after three rounds? Ask the `tech-lead`, with both sides put fairly. If
that doesn't settle it, open the pull request as a draft, describe the open question
in it, and go on with something else. The maintainer decides.

## 4. Open it

Push the branch and open the pull request. Write it for a person who has two minutes:

```markdown
One or two sentences: what is different now, and why.

- What a player or developer will notice
- A decision worth knowing about, and the reason

**Tested:** what you ran and what you saw.
**Not tested:** what you couldn't.
```

Title: plain words, what it does ("Cars leave skid marks"). Don't describe the
review or how it was made. If the code needs new media to work, say so: whoever
merges it can't get that from git.

Commit messages follow the same style: a short first line, and a body only if the
reason isn't obvious.

## 5. Merge

Wait for CI (`gh pr checks --watch`). If it fails, find out why. Don't just run it
again.

In an autonomous run, merge it yourself once the reviewer has approved the code
that is in it and CI passes: `gh pr merge --squash --delete-branch`. Otherwise leave
the merge to the maintainer.

Then update `main` and check that it still works before building on it.

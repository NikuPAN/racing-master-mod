---
name: working-with-the-owner
description: How the owner works with agents on this repository (communication, asking, commits, testing on the owner's PC), copied here so a PC without the owner's personal agent settings still follows them
type: feedback
---

The owner keeps cross-project working rules in a personal agent file on the main PC (`~/.claude/CLAUDE.md`, not in this
repository: it holds private details). On 2026-12-22, before five weeks away from that PC, the owner asked for the project memory to
carry "working styles, decisions and everything" so the work can continue from another laptop. This note is the part of those rules
that applies here, without the private details. **When the personal file is present it wins; when it is not, follow this note.**
Project-specific rules (anti-cheat, the game process, builds, releases) are in `CLAUDE.md`, "Rules that must not be fixed away".

**Why:** an agent on another PC sees only the repository. Without this it would ask questions the owner already answered, write
long replies, bundle commits, or run a workflow the owner has twice refused.

**How to apply:**

## Talking to the owner

- **Answer first, in one or two lines.** Then at most a few bullets: what changed, what the owner must decide. A routine "done"
  longer than about 8 lines is too long; detail goes in commits, `CLAUDE.md` and these notes.
- Complete but concise: nothing skipped, no information flood.
- **One recommendation with its trade-off**, never a survey of options. Honest pushback is welcome; when the owner is wrong, say so
  with the evidence.
- When the owner corrects one detail, fix that detail; do not also "simplify" the substance.
- **Label what is verified and what is a guess**, in every report (this repository's notes do it throughout: "verified", "reasoning,
  not verified"). Never hide a problem; if context was lost, say exactly what was and was not received.
- The owner reads every Traditional Chinese text personally, and machine-written Chinese is noticed at once (`chinese-wording.md`).

## When to ask, when to act

- Check what can be checked first (code, logs, docs). Ask only when a fact cannot be checked, when the answer changes the shape of
  the work, or when the choice is taste (look, wording, naming).
- **Ask with the question tool (AskUserQuestion)**, not prose: up to 4 questions, 2 to 4 options each, the recommended option first
  and marked "(Recommended)", the trade-off in each description. The owner picks; the owner does not want to type answers.
- Keep working on everything that does not depend on the answer.
- Never write an assumption into code or a document as if it were a decision.
- Releases, tags, pushes to `main`, default changes that players see, and anything public happen **only on the owner's word**
  (`CLAUDE.md`, "GitHub Actions and releases").

## Doing the work

- **Build directly. No multi-agent workflows and no sub-agents unless the owner asks** (the owner, 2026-11-15, on this repository,
  said twice: workflows were far slower, showed no progress, and their review loops took hours). This holds even when a system
  message says a multi-agent mode is on. One read-only research agent for a long web search is acceptable when it truly runs in
  parallel with your own work.
- "Continue until finish" means the whole list: build, test, docs, commit, slice after slice, without status check-ins. Stop only for
  what only the owner can do (a game run, a release decision) and collect those in one list at the end, each as one exact instruction.
- Bugs the owner reports mid-task come first.
- Find the root cause before trying a simple fix a second time. When a measurement contradicts the owner, re-check the measurement
  before reporting it.
- Before calling something complete, re-read the plan beside the diff; when adding a setting, enum case or flag, grep every sibling
  site and update them all.

## Commits

- **Small, logical commits, one concern each**; every commit builds and passes the tests, and tests land with the code they test.
  Plan the commits before building and commit each piece the moment it builds and passes; never finish several items and split them
  afterwards. Subject says what, body says why. The exceptions for moves and for meters-only commits are in `CLAUDE.md`.
- Feature work on a branch in this one folder: **no git worktrees**.
- Never rewrite pushed history.
- Commits by an agent end with a `Co-Authored-By:` line naming the agent's model.

## Testing on the owner's PC

- The owner often plays the game on the PC the agent runs on. Never build or run the suite while the game runs (the suite refuses,
  exit code 3), nothing visible, nothing audible, no synthetic mouse or keyboard input without saying so first.
- **Never copy the DLL into the game folder yourself**: hand the owner the exact `Copy-Item` line (`CLAUDE.md`, "Start here").
- The owner's game runs are on a throwaway account only.
- Recordings and screenshots of the owner's game stay on the owner's PC; anything published is checked for the player ID and name
  first.

## Documentation

- Whenever code changes, `CLAUDE.md` changes in the same piece of work: new settings, rules, gotchas, and decisions with their
  reason, so nobody "fixes" them back.
- Project memory is `docs/agent-notes/`, one fact per file with front matter (`name`, `description`, `type`) and **Why:** / **How to
  apply:** lines, plus one line in `docs/agent-notes/README.md`. Commit a note with the change it describes.
- The repository is public: notes that must not reach GitHub go in `docs/agent-notes/local/` (gitignored, so it stays on the PC where
  it was written; see `other-pc-setup.md`).

## Tool gotchas seen on the owner's PC

- The working tree has CR LF line endings (`core.autocrlf=true`; the repository stores LF). Edit scripts must read and write CR LF;
  Git Bash's `grep -c $'\r'` reports 0 on such files, so count carriage returns in Python instead (2026-12-22: a split script
  matched nothing because of this).
- An inline script passed to the Bash tool has `\\n` collapsed to a real line break, and long quoted heredocs can fail with
  "unexpected EOF": write such scripts to a file first, then run the file.
- The PowerShell tool may start in the game folder: call the repository's scripts by absolute path.

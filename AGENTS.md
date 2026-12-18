# Paddle League working agreements

## One worktree per agent and task

Reserve the original clone for the owner's Unreal Editor and manual playtests.
Every agent and contributor must use a separate Git worktree for every task,
including read-only searches, code reviews, planning and documentation.
Parallel agents each need their own worktree, even on the same task.

1. **Start every new task from freshly fetched GitHub `origin/main`** unless
   the owner specifies another revision. This includes read-only tasks.
   Local `main` may lag behind GitHub, so never base work on it. If the
   fetch fails, report it and stop setup. Never silently use a cached ref.
2. Run `git worktree list` and create a dedicated worktree at the fetched
   commit. For an automatically created worktree, verify its starting commit
   first. If stale, create a fresh one. When resuming the same task, preserve
   its existing worktree and changes. Only instruction discovery, Git setup
   and updating local `main` belong in the original clone.
3. Switch to the new directory, verify its root and HEAD, and read the
   `AGENTS.md` there before inspecting project files.
   Use that root for every command, file tool, IDE, build and test. Some tools
   keep the original working directory between calls, so set paths explicitly.
4. If setup fails or the task needs uncommitted files from another checkout,
   ask for a snapshot or explicit access. Never fall back to a shared checkout.

PowerShell example for Codex on Windows, run from the repo root. Use a fresh
task name each time. For a read-only task, use the detached command instead
of creating a branch.

```powershell
$task = 'review-lobby-01'
$tree = Join-Path $HOME ".codex\worktrees\$task\Paddle League"
git fetch --no-tags --no-write-fetch-head origin refs/heads/main:refs/remotes/origin/main
if ($LASTEXITCODE -ne 0) { throw 'Could not refresh origin/main' }
$base = git rev-parse --verify 'refs/remotes/origin/main^{commit}'
if ($LASTEXITCODE -ne 0) { throw 'Missing origin/main' }
git worktree add -b "codex/$task" "$tree" "$base"
# Read-only alternative: git worktree add --detach "$tree" "$base"
if ($LASTEXITCODE -ne 0) { throw 'Worktree setup failed' }
Set-Location -LiteralPath $tree -ErrorAction Stop
git rev-parse --show-toplevel
if ((git rev-parse HEAD) -ne $base) { throw 'Unexpected worktree revision' }
```

## Keep Unreal sessions separate

- Launch the absolute path to your worktree's `PaddleLeague.uproject`.
  Keep builds, logs, captures and test profiles in that tree. Use a distinct
  `-UserDir` under its `Saved` directory for each test player.
- **Reserve port 8000 for the owner.** Both `.codex/config.toml` and
  `.mcp.json` point there. Give each agent editor or commandlet its own unused
  `-ModelContextProtocolPort=N`. For MCP, use a session-specific endpoint and
  verify the listener's process and project path before connecting. Skip MCP
  if you cannot verify the target.
- For `Tools\TestLan.ps1`, choose an unused `-Port N` with the next two ports
  free too. The script uses them for the two editor listeners. Check other
  launchers for shared defaults before running them.
- Check free space before large builds or packaging. Coordinate heavy jobs
  during playtests. Stop only processes you started for this task.

## Keep the backlog current

**Review [TODO.md](TODO.md) before handing off or merging any change.**
Check all three sections against the diff and actual test results, even
when the feature was never listed. Commit backlog updates alongside the
change on the same branch. Leave the file alone if nothing is affected.

- **Open work** — Remove completed items. For partial work, describe only
  what remains. Add concrete follow-ups and update affected counts or links.
- **Tests still needed** — Keep or add specific checks that remain unverified.
  Remove a check only when it passed or no longer applies. Keep hands-on
  playtests open until someone confirms the result.
- **Future ideas** — Remove implemented ideas. Move any remaining work or
  testing to the appropriate section. Keep proposals separate from commitments.

After the final fetch before publishing, recheck the backlog against the
combined changes. Preserve other contributors' updates and avoid duplicates.
In the handoff, say what changed in `TODO.md` or briefly explain why no
update was needed.

## Handoff and cleanup

Git branches, stashes and repository configuration are shared. Leave other
tasks' worktrees, refs and stashes alone. Report the task branch and any
remaining work.

**“Merge it” means merge on GitHub immediately.** Unless the owner specifies
another target, publish the requested changes to GitHub's `main` from the
task worktree. Fetch the target again before publishing. If it advanced,
reconcile the changes in the task worktree and repeat the relevant checks.
Merge the corresponding PR if one exists. Otherwise verify the outgoing
commits and use a fast-forward push or a GitHub PR as needed.
Respect branch protections, never force-push, and verify the result on GitHub.
Report any pending checks or blockers. Then update local `main` as below.

Remove finished, disposable worktrees with `git worktree remove "<path>"`
from outside the tree after checking for uncommitted work and valuable ignored
files such as captures. Keep worktrees needed for review. Never force removal.

## Keep local `main` current

Local `main` in the original clone is the owner's playtest version. Keep it
level with GitHub's `main`: fast-forward it after every merge to GitHub,
and whenever the owner asks. Anyone may do this, since all task work
happens in worktrees. Run these steps in the original clone:

1. Check that `main` is checked out and `git status` shows no modified
   tracked files. Untracked files belong to the owner: leave them alone.
2. Make sure no Unreal Editor, game or build is using the original clone.
   Check running `UnrealEditor` processes for its `.uproject` path.
3. Fetch `origin/main` as in the worktree setup above, then run
   `git merge --ff-only refs/remotes/origin/main`.

Never reset, rebase, stash, force or create merge commits on local `main`.
If any check fails, or the fast-forward is refused, skip the update and
report why. In the handoff, give the new local `main` commit and mention
it when `Source` changed, because the editor needs a rebuild.

# Paddle League working agreements

## One worktree per agent and task

Reserve the original clone for the owner's Unreal Editor and manual playtests.
Every agent and contributor must use a separate Git worktree for every task,
including read-only searches, code reviews, planning and documentation.
Parallel agents each need their own worktree, even on the same task.

1. Before reading project files, read these instructions and run `git worktree list`.
   If this session already has a dedicated worktree for this task, use it.
   Otherwise create one from the requested revision (local `main` by default).
   Only instruction discovery and Git setup belong in the original clone.
2. Switch to the new directory and check `git rev-parse --show-toplevel`.
   Use that root for every command, file tool, IDE, build and test. Some tools
   keep the original working directory between calls, so set paths explicitly.
3. If setup fails or the task needs uncommitted files from another checkout,
   ask for a snapshot or explicit access. Never fall back to a shared checkout.

PowerShell example for Codex on Windows, run from the repo root. Use a fresh
task name each time. For a read-only task, use the detached command instead
of creating a branch.

```powershell
$task = 'review-lobby-01'
$tree = Join-Path $HOME ".codex\worktrees\$task\Paddle League"
git worktree add -b "codex/$task" "$tree" main
# Read-only alternative: git worktree add --detach "$tree" main
if ($LASTEXITCODE -ne 0) { throw 'Worktree setup failed' }
Set-Location -LiteralPath $tree -ErrorAction Stop
git rev-parse --show-toplevel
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

## Handoff and cleanup

Git branches, stashes and repository configuration are shared. Leave other
tasks' worktrees, refs and stashes alone. Report the task branch and any
remaining work.

**“Merge it” means merge on GitHub immediately.** Unless the owner specifies
another target, publish the requested changes to GitHub's `main` from the
task worktree. Merge the corresponding PR if one exists. Otherwise verify
the outgoing commits and use a fast-forward push or a GitHub PR as needed.
Respect branch protections, never force-push, and verify the result on GitHub.
Report any pending checks or blockers. Leave local `main` and the owner's
checkout untouched unless the owner explicitly requests a local update.

Remove finished, disposable worktrees with `git worktree remove "<path>"`
from outside the tree after checking for uncommitted work and valuable ignored
files such as captures. Keep worktrees needed for review. Never force removal.

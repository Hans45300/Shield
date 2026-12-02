---
name: shield-windows-powershell
description: Provide development commands and file/Git procedures compatible with Windows and restricted PowerShell in the Shield repository.
---

# Windows and Restricted PowerShell

- Provide commands compatible with Windows PowerShell under a restricted execution policy (never propose running `.ps1` scripts or changing `ExecutionPolicy`).
- Do not assume Bash or Unix utilities (`grep`, `sed`, `awk`, `rm -rf`, `touch`) are available; use native PowerShell cmdlets (`Select-String`, `Get-ChildItem`, `Remove-Item`, `New-Item`) or standard `git` / `cmake` commands.
- Avoid chaining commands with `&&` (which fails in Windows PowerShell 5.1); present commands line-by-line or use `;` with explicit error checks when needed.
- Always specify `-Encoding UTF8` when proposing PowerShell file-writing cmdlets (`Set-Content`, `Out-File`) to avoid Windows-1252 / UTF-16 encoding corruption.
- Never propose commands that trigger builds, compilations, or test runs (these are strictly reserved for the developer).
- Briefly explain the effect of any command that modifies files or Git state before presenting it, and avoid destructive operations (such as `git reset --hard` or `Remove-Item -Recurse -Force` without explicit confirmation).

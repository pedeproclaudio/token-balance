# Token Balance - PC-side installer (Windows)
# Copies the status line script and hooks it into Claude Code (~\.claude\settings.json).
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$claudeDir = Join-Path $env:USERPROFILE '.claude'
$dir = Join-Path $claudeDir 'puck'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Copy-Item (Join-Path $here 'puck-statusline.ps1') (Join-Path $dir 'puck-statusline.ps1') -Force
Copy-Item (Join-Path $here 'puck-permission.ps1') (Join-Path $dir 'puck-permission.ps1') -Force
Copy-Item (Join-Path $here 'puck-ping.ps1') (Join-Path $dir 'puck-ping.ps1') -Force
$cfg = Join-Path $dir 'config.txt'
if (-not (Test-Path $cfg)) { "host=puck.local" | Set-Content -Path $cfg -Encoding ASCII }
Write-Host "[ok] Script copied to $dir"

$settingsPath = Join-Path $claudeDir 'settings.json'
$scriptPath = (Join-Path $dir 'puck-statusline.ps1') -replace '\\', '/'
$cmd = "powershell -NoProfile -ExecutionPolicy Bypass -File $scriptPath"

$settings = $null
if (Test-Path $settingsPath) {
  $txt = Get-Content $settingsPath -Raw
  if ($txt.Trim().Length -gt 0) { $settings = $txt | ConvertFrom-Json }
  Copy-Item $settingsPath ($settingsPath + '.before-puck') -Force
  Write-Host "[ok] Settings backed up to settings.json.before-puck"
}
if ($null -eq $settings) { $settings = New-Object PSObject }

if ($settings.PSObject.Properties.Name -contains 'statusLine') {
  $old = $settings.statusLine.command
  if ($old -and $old -notmatch 'puck-statusline') {
    Write-Host "[note] You already had a status line: $old"
    Write-Host "       It was replaced by the puck one (the old one is in the backup)."
  }
  $settings.PSObject.Properties.Remove('statusLine')
}
$sl = [ordered]@{ type = 'command'; command = $cmd; refreshInterval = 30 }
$settings | Add-Member -NotePropertyName 'statusLine' -NotePropertyValue $sl
$json = $settings | ConvertTo-Json -Depth 50
[System.IO.File]::WriteAllText($settingsPath, $json, (New-Object System.Text.UTF8Encoding $false))
Write-Host "[ok] Status line enabled in Claude Code"

# Claude Code hooks -> the companion shows what Claude is doing (fire-and-forget, never slows Claude down)
$puckHost = 'puck.local'
foreach ($line in (Get-Content $cfg)) { if ($line -match '^\s*host\s*=\s*(\S+)') { $puckHost = $Matches[1] } }
function PuckHook([string]$state) {
  return [ordered]@{ type = 'command'; command = "curl.exe -s -m 3 http://$puckHost/act?s=$state"; async = $true; timeout = 5 }
}
$permPath = (Join-Path $dir 'puck-permission.ps1') -replace '\\', '/'
$want = [ordered]@{
  UserPromptSubmit = @( [ordered]@{ hooks = @( (PuckHook 'think') ) } )
  PreToolUse = @(
    [ordered]@{ matcher = 'Bash|PowerShell'; hooks = @( (PuckHook 'run') ) },
    [ordered]@{ matcher = 'Read'; hooks = @( (PuckHook 'read') ) },
    [ordered]@{ matcher = 'Grep|Glob|LS'; hooks = @( (PuckHook 'search') ) },
    [ordered]@{ matcher = 'Edit|Write|MultiEdit|NotebookEdit'; hooks = @( (PuckHook 'write') ) },
    [ordered]@{ matcher = 'WebFetch|WebSearch'; hooks = @( (PuckHook 'web') ) },
    [ordered]@{ matcher = 'Task|Agent'; hooks = @( (PuckHook 'agents') ) } )
  PostToolUse = @( [ordered]@{ matcher = '*'; hooks = @( (PuckHook 'think') ) } )
  Notification = @( [ordered]@{ matcher = 'permission_prompt|elicitation_dialog'; hooks = @( (PuckHook 'ask') ) } )
  Stop = @( [ordered]@{ hooks = @( (PuckHook 'done') ) } )
  PermissionRequest = @( [ordered]@{ matcher = '*'; hooks = @( [ordered]@{ type = 'command'; command = "powershell -NoProfile -ExecutionPolicy Bypass -File $permPath"; timeout = 45 } ) } )
}
if (-not ($settings.PSObject.Properties.Name -contains 'hooks') -or $null -eq $settings.hooks) {
  $settings | Add-Member -NotePropertyName 'hooks' -NotePropertyValue (New-Object PSObject) -Force
}
foreach ($ev in $want.Keys) {
  $keep = @()
  if ($settings.hooks.PSObject.Properties.Name -contains $ev) {
    foreach ($entry in @($settings.hooks.$ev)) {
      $isPuck = $false
      foreach ($h in @($entry.hooks)) { if ($h.command -match '/act\?s=|puck-permission') { $isPuck = $true } }
      if (-not $isPuck) { $keep += $entry }
    }
    $settings.hooks.PSObject.Properties.Remove($ev)
  }
  $all = [object[]]($keep + $want[$ev])
  $settings.hooks | Add-Member -NotePropertyName $ev -NotePropertyValue $all
}
$json = $settings | ConvertTo-Json -Depth 50
[System.IO.File]::WriteAllText($settingsPath, $json, (New-Object System.Text.UTF8Encoding $false))
Write-Host "[ok] Companion hooks enabled (puck at $puckHost)"

# Scheduled refresh: a quick check every minute, only while the Claude app is open. It asks Claude for
# new numbers at the interval chosen on the puck ("Usage refresh", 5 min unless changed)
# (covers usage from the Claude app chat, which has no status line or hooks)
$pingPath = Join-Path $dir 'puck-ping.ps1'
$taskName = 'Token Balance puck ping'
try {
  $psArgs = "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$pingPath`""
  $conhost = Join-Path $env:WINDIR 'System32\conhost.exe'
  $action = New-ScheduledTaskAction -Execute $conhost -Argument "--headless powershell.exe $psArgs"
  $trigger = New-ScheduledTaskTrigger -Once -At ((Get-Date).AddMinutes(1)) -RepetitionInterval (New-TimeSpan -Minutes 1)
  $set = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable `
    -ExecutionTimeLimit (New-TimeSpan -Minutes 3) -MultipleInstances IgnoreNew
  $princ = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
  Register-ScheduledTask -TaskName $taskName -Action $action -Trigger $trigger -Settings $set -Principal $princ `
    -Description 'Sends Claude plan usage to the Token Balance puck while the Claude app is open, at the interval chosen on the puck.' -Force | Out-Null
  Write-Host "[ok] Scheduled task '$taskName' (interval set on the puck, only while the Claude app is open)"
} catch {
  Write-Host "[note] Could not create the scheduled task: $($_.Exception.Message)" -ForegroundColor Yellow
}

# the usage numbers need Claude Code for the terminal, signed in (the Claude app has its own sign-in, which does not count)
$claudeExe = (Get-Command claude -ErrorAction SilentlyContinue).Source
if (-not $claudeExe) { $claudeExe = Join-Path $env:USERPROFILE '.local\bin\claude.exe' }
if (-not (Test-Path $claudeExe)) {
  Write-Host "[to do] Claude Code for the terminal is not installed. Without it the puck has no usage numbers." -ForegroundColor Yellow
  Write-Host "        Install it from https://code.claude.com/docs/en/setup, then run: claude auth login" -ForegroundColor Yellow
} else {
  $auth = ''
  try { $auth = @(& $claudeExe auth status) -join ' ' } catch { }
  if ($auth -match '"loggedIn"\s*:\s*true') { Write-Host "[ok] Claude Code is signed in" }
  elseif ($auth -match '"loggedIn"\s*:\s*false') { Write-Host "[to do] Claude Code is not signed in. Open a terminal and run: claude auth login" -ForegroundColor Yellow }
  else { Write-Host "[note] Could not check the sign-in. If the puck shows no numbers, run: claude auth login" -ForegroundColor Yellow }
}

# connection test with the puck
Write-Host "Looking for the puck at $puckHost..."
try {
  $r = Invoke-WebRequest -Uri "http://$puckHost/beep" -TimeoutSec 5 -UseBasicParsing
  if ($r.StatusCode -eq 200) { Write-Host "[ok] Puck found (it should have beeped)." -ForegroundColor Green }
} catch {
  Write-Host "[note] Could not reach the puck right now. Check that it is on and on the same Wi-Fi as this PC." -ForegroundColor Yellow
  Write-Host "       If $puckHost does not answer, open $cfg, set host=<IP shown on the puck> and run install.bat again."
}
Write-Host ""
Write-Host "Done. Open (or reopen) Claude Code: the numbers show up on the puck after Claude's first reply."

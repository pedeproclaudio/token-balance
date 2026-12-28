# Token Balance - shows Claude Code's permission requests on the puck (Allow / Deny).
# Claude Code runs this as a PermissionRequest hook and passes the request as JSON on standard input.
# If the puck is off, the setting is off, or nobody answers in time, it prints nothing
# and Claude Code asks in the terminal as usual.
$ErrorActionPreference = 'SilentlyContinue'
$dir = Join-Path $env:USERPROFILE '.claude\puck'
$target = 'puck.local'
$cfg = Join-Path $dir 'config.txt'
if (Test-Path $cfg) { foreach ($line in Get-Content $cfg) { if ($line -match '^\s*host\s*=\s*(\S+)') { $target = $Matches[1] } } }

function Get-Puck([string]$path, [int]$ms) {
  try {
    $r = [System.Net.WebRequest]::Create("http://$target$path")
    $r.Timeout = $ms; $r.ReadWriteTimeout = $ms
    $resp = $r.GetResponse(); $sr = New-Object System.IO.StreamReader($resp.GetResponseStream())
    $t = $sr.ReadToEnd(); $resp.Close(); return $t.Trim()
  } catch { return $null }
}

$raw = [Console]::In.ReadToEnd()
$d = $null; try { $d = $raw | ConvertFrom-Json } catch { }
if (-not $d) { exit 0 }

$tool = [string]$d.tool_name
# Questions and plan approvals are not yes/no: they must be read and answered on the PC.
# Allow on the puck would answer them blank. The puck only shows "needs you".
if ($tool -match '^(AskUserQuestion|ExitPlanMode)$' -or $tool -match '__(request_access|request_full_control)$') {
  Get-Puck "/act?s=ask" 800 | Out-Null
  exit 0
}
$i = $d.tool_input
$desc = ''
if ($i) {
  foreach ($k in @('command', 'file_path', 'url', 'pattern', 'query', 'description', 'prompt')) {
    if ($i.$k) { $desc = [string]$i.$k; break }
  }
}
$desc = ($desc -replace '\s+', ' ').Trim()
if ($desc.Length -gt 90) { $desc = $desc.Substring(0, 90) }

$r = Get-Puck ("/perm/new?tool=" + [Uri]::EscapeDataString($tool) + "&desc=" + [Uri]::EscapeDataString($desc)) 1500
if (-not $r -or $r -eq 'off' -or $r -notmatch '^(\d+),(\d+)$') { exit 0 }
$id = $Matches[1]; $secs = [int]$Matches[2]

$deadline = (Get-Date).AddSeconds($secs + 1)
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Milliseconds 300
  $s = Get-Puck "/perm/state?id=$id" 800
  if ($s -eq 'allow') {
    Write-Output '{"hookSpecificOutput":{"hookEventName":"PermissionRequest","decision":{"behavior":"allow"}}}'
    exit 0
  }
  if ($s -eq 'deny') {
    Write-Output '{"hookSpecificOutput":{"hookEventName":"PermissionRequest","decision":{"behavior":"deny","message":"Denied on the puck."}}}'
    exit 0
  }
  if ($s -eq 'gone') { exit 0 }
}
Get-Puck "/perm/cancel?id=$id" 800 | Out-Null
exit 0

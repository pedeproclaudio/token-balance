# Token Balance - removes everything install.ps1 added. Your other Claude Code settings are kept.
param([switch]$KeepTask)
$ErrorActionPreference = 'Stop'
$claudeDir = Join-Path $env:USERPROFILE '.claude'
$settingsPath = Join-Path $claudeDir 'settings.json'
if (Test-Path $settingsPath) {
  $s = Get-Content $settingsPath -Raw | ConvertFrom-Json
  Copy-Item $settingsPath ($settingsPath + '.before-puck-uninstall') -Force
  if ($s.statusLine -and $s.statusLine.command -match 'puck-statusline') { $s.PSObject.Properties.Remove('statusLine') }
  if ($s.hooks) {
    foreach ($ev in @($s.hooks.PSObject.Properties.Name)) {
      $keep = @(@($s.hooks.$ev) | Where-Object { -not (@($_.hooks) | Where-Object { $_.command -match '/act\?s=|puck-permission' }) })
      if ($keep.Count) { $s.hooks.$ev = [object[]]$keep } else { $s.hooks.PSObject.Properties.Remove($ev) }
    }
    if (-not @($s.hooks.PSObject.Properties).Count) { $s.PSObject.Properties.Remove('hooks') }
  }
  [System.IO.File]::WriteAllText($settingsPath, ($s | ConvertTo-Json -Depth 50), (New-Object System.Text.UTF8Encoding $false))
  Write-Host "[ok] Puck status line and hooks removed (backup: settings.json.before-puck-uninstall)"
}
if (-not $KeepTask) {
  Unregister-ScheduledTask -TaskName 'Token Balance puck ping' -Confirm:$false -ErrorAction SilentlyContinue
  Write-Host "[ok] Scheduled task removed"
}
$dir = Join-Path $claudeDir 'puck'
if (Test-Path $dir) { Remove-Item $dir -Recurse -Force; Write-Host "[ok] $dir removed" }
Write-Host "Done. Restart Claude Code."

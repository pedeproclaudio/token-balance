# Token Balance - refreshes the puck's usage numbers while the Claude app is open.
# Windows Task Scheduler runs it every minute (task "Token Balance puck ping"), but most runs only
# ask the puck how old its numbers are and stop. Claude is asked at the interval chosen on the puck
# ("Usage refresh": 1, 5, 10, 20 or 30 min).
# Asks Claude Code itself for a tiny Haiku reply and reads the usage it reports
# (rate_limit_event in stream-json). No tokens are read, no website is scraped.
$ErrorActionPreference = 'SilentlyContinue'
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$dir = Join-Path $env:USERPROFILE '.claude\puck'
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
$logPath = Join-Path $dir 'ping.log'
function Log([string]$m) {
  $line = (Get-Date).ToString('yyyy-MM-dd HH:mm') + '  ' + $m
  $old = @(); if (Test-Path $logPath) { $old = @(Get-Content $logPath -Tail 199) }
  ($old + $line) | Set-Content -Path $logPath -Encoding ASCII
}

# 1) only while the Claude desktop app is running
$app = Get-Process -Name 'claude' | Where-Object { $_.Path -match '\\WindowsApps\\Claude_|\\AnthropicClaude\\' } | Select-Object -First 1
if (-not $app -and -not ($args -contains '-force')) { exit 0 }

# 2) skip only if the PUCK says it already holds fresh numbers (it may have restarted since the last send)
$now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
$statePath = Join-Path $dir 'state.json'
$state = @{ last = 0; payload = ''; failUntil = 0; ip = ''; ipTime = 0 }
if (Test-Path $statePath) {
  try { $s = Get-Content $statePath -Raw | ConvertFrom-Json; foreach ($k in @('last','payload','failUntil','ip','ipTime')) { if ($null -ne $s.$k) { $state[$k] = $s.$k } } } catch { }
}
$cfgHost = 'puck.local'
$cfg0 = Join-Path $dir 'config.txt'
if (Test-Path $cfg0) { foreach ($l in Get-Content $cfg0) { if ($l -match '^\s*host\s*=\s*(\S+)') { $cfgHost = $Matches[1] } } }
$puckAge = $null; $every = 5; $ended = $false; $answered = $false
try {
  $q = Invoke-WebRequest -Uri "http://$cfgHost/usage" -UseBasicParsing -TimeoutSec 4
  $answered = $true
  $j = $q.Content | ConvertFrom-Json
  if (@(1, 5, 10, 20, 30) -contains [int]$j.every) { $every = [int]$j.every }
  if ($null -ne $j.ended -and [int]$j.ended -eq 1) { $ended = $true }
  if ($null -ne $j.has) { if ([int]$j.has -eq 1) { $puckAge = [long]$j.age } else { $puckAge = -1 } }
} catch { }
if (-not ($args -contains '-force')) {
  if (-not $answered) { exit 0 }                       # puck off or away: do not spend a request on it
  if ($null -eq $puckAge) { $puckAge = $now - [long]$state.last }   # older firmware (no "age" in the reply)
  $limit = $every * 60 - 15
  if ($ended) { $limit = [Math]::Min($limit, 285) }    # the 5h window is over: get the new one soon
  if (-not $ended -and $puckAge -ge 0 -and $puckAge -lt $limit) { exit 0 }
  # never ask Claude more often than the chosen interval, not even after an error
  $tryPath = Join-Path $dir 'ping.try'
  if (Test-Path $tryPath) {
    $since = ((Get-Date).ToUniversalTime() - (Get-Item $tryPath).LastWriteTimeUtc).TotalSeconds
    if ($since -ge 0 -and $since -lt $limit) { exit 0 }
  }
  Set-Content -Path $tryPath -Value $now -Encoding ASCII
}

# 3) tiny request through Claude Code (no tools, no user hooks/MCP, nothing saved to history)
$claude = (Get-Command claude -ErrorAction SilentlyContinue).Source
if (-not $claude) { $claude = Join-Path $env:USERPROFILE '.local\bin\claude.exe' }
if (-not (Test-Path $claude)) { Log 'error: claude CLI not found'; exit 0 }
$work = Join-Path $env:TEMP 'puck-ping'
New-Item -ItemType Directory -Force -Path $work | Out-Null
Push-Location $work
$out = & $claude -p 'ok' --output-format stream-json --verbose --model haiku --setting-sources project --strict-mcp-config --max-turns 1 --tools '""' --system-prompt 'Reply with: ok' --no-session-persistence
Pop-Location

$f = $null; $fr = $null; $w = $null; $wr = $null
foreach ($line in @($out)) {
  if ($line -notmatch '"rate_limit_event"') { continue }
  try { $ev = $line | ConvertFrom-Json } catch { continue }
  $uw = $ev.rate_limit_info.unifiedWindows
  if ($uw.five_hour) { $f = [double]$uw.five_hour.utilization * 100; $fr = $uw.five_hour.resetsAt }
  if ($uw.seven_day) { $w = [double]$uw.seven_day.utilization * 100; $wr = $uw.seven_day.resetsAt }
}
if ($null -eq $f -and $null -eq $w) { Log 'error: no usage in the reply'; exit 0 }

# 4) send to the puck (same format as the status line)
function Fmt($v) { if ($null -eq $v) { return '' } return ([double]$v).ToString('0.##', $inv) }
$pp = @()
if ($null -ne $f) { $pp += 'f=' + (Fmt $f) + '&fr=' + (Fmt $fr) }
if ($null -ne $w) { $pp += 'w=' + (Fmt $w) + '&wr=' + (Fmt $wr) }
$payload = $pp -join '&'

$target = 'puck.local'
$cfg = Join-Path $dir 'config.txt'
if (Test-Path $cfg) { foreach ($l in Get-Content $cfg) { if ($l -match '^\s*host\s*=\s*(\S+)') { $target = $Matches[1] } } }
$ip = $null; $parsed = $null
if ([System.Net.IPAddress]::TryParse($target, [ref]$parsed)) { $ip = $target }
elseif ($state.ip -and ($now - [long]$state.ipTime) -lt 86400) { $ip = $state.ip }
else {
  try {
    $t = [System.Net.Dns]::GetHostAddressesAsync($target)
    if ($t.Wait(4000)) { $a = $t.Result | Where-Object { $_.AddressFamily -eq 'InterNetwork' } | Select-Object -First 1; if ($a) { $ip = $a.ToString(); $state.ip = $ip; $state.ipTime = $now } }
  } catch { }
}

$ok = $false
if ($ip) {
  $tz = [int][TimeZoneInfo]::Local.GetUtcOffset([DateTime]::Now).TotalMinutes
  $client = New-Object System.Net.Sockets.TcpClient
  try {
    if ($client.ConnectAsync($ip, 80).Wait(2000) -and $client.Connected) {
      $stream = $client.GetStream()
      $req = "GET /usage?$payload&t=$now&tz=$tz HTTP/1.0`r`nHost: puck`r`nConnection: close`r`n`r`n"
      $bytes = [System.Text.Encoding]::ASCII.GetBytes($req)
      $stream.Write($bytes, 0, $bytes.Length); $stream.Flush()
      $stream.ReadTimeout = 2000
      $buf = New-Object byte[] 64
      $n = $stream.Read($buf, 0, $buf.Length)
      if ($n -gt 0 -and [System.Text.Encoding]::ASCII.GetString($buf, 0, $n) -match '^HTTP/1\.\d 200') { $ok = $true }
    }
  } catch { } finally { $client.Close() }
}

if ($ok) { $state.last = $now; $state.payload = $payload; $state.failUntil = 0; Log ("sent: 5h " + (Fmt $f) + "%  week " + (Fmt $w) + "%") }
else { Log ("error: puck not reachable at $target (5h " + (Fmt $f) + "%)") }
($state | ConvertTo-Json -Compress) | Set-Content -Path $statePath -Encoding ASCII
exit 0

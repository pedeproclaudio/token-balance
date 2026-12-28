# Token Balance - Claude Code status line that also sends usage to the puck.
# Claude Code runs this script and passes a JSON object on standard input.
# Uses only rate_limits.five_hour / seven_day, which Claude Code itself provides.
$ErrorActionPreference = 'SilentlyContinue'
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$dir = Join-Path $env:USERPROFILE '.claude\puck'
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }

$raw = [Console]::In.ReadToEnd()
$d = $null
try { $d = $raw | ConvertFrom-Json } catch { }

$f = $null; $fr = $null; $w = $null; $wr = $null
if ($d -and $d.rate_limits) {
  if ($d.rate_limits.five_hour) { $f = $d.rate_limits.five_hour.used_percentage; $fr = $d.rate_limits.five_hour.resets_at }
  if ($d.rate_limits.seven_day) { $w = $d.rate_limits.seven_day.used_percentage; $wr = $d.rate_limits.seven_day.resets_at }
}

# ---- status line in Claude Code ----
$parts = @()
if ($d -and $d.model -and $d.model.display_name) { $parts += $d.model.display_name }
if ($null -ne $f) { $parts += ('5h ' + [Math]::Round([double]$f).ToString($inv) + '%') }
if ($null -ne $w) { $parts += ('week ' + [Math]::Round([double]$w).ToString($inv) + '%') }
Write-Output ($parts -join ' | ')

if ($null -eq $f -and $null -eq $w) { exit 0 }

# ---- send to the puck (fast; gives up quickly if it is offline) ----
$now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
$statePath = Join-Path $dir 'state.json'
$state = @{ last = 0; payload = ''; failUntil = 0; ip = ''; ipTime = 0 }
if (Test-Path $statePath) {
  try { $s = Get-Content $statePath -Raw | ConvertFrom-Json; foreach ($k in @('last','payload','failUntil','ip','ipTime')) { if ($null -ne $s.$k) { $state[$k] = $s.$k } } } catch { }
}

function Fmt($v) { if ($null -eq $v) { return '' } return ([double]$v).ToString('0.##', $inv) }
# only the windows that are present (Claude Code can leave one out; older firmware zeroed it on an empty value)
$pp = @()
if ($null -ne $f) { $pp += 'f=' + (Fmt $f) + '&fr=' + (Fmt $fr) }
if ($null -ne $w) { $pp += 'w=' + (Fmt $w) + '&wr=' + (Fmt $wr) }
$payload = $pp -join '&'
if ($null -eq $f -or $null -eq $w) {
  $lp = Join-Path $dir 'statusline.log'
  ((Get-Date).ToString('yyyy-MM-dd HH:mm:ss') + '  partial rate_limits: ' + ($d.rate_limits | ConvertTo-Json -Compress)) | Add-Content -Path $lp -Encoding ASCII
}

if ($now -lt [long]$state.failUntil) { exit 0 }
if ($payload -eq $state.payload -and ($now - [long]$state.last) -lt 30) { exit 0 }

$target = 'puck.local'
$cfg = Join-Path $dir 'config.txt'
if (Test-Path $cfg) { foreach ($line in Get-Content $cfg) { if ($line -match '^\s*host\s*=\s*(\S+)') { $target = $Matches[1] } } }

$ip = $null
$parsed = $null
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
    if ($client.ConnectAsync($ip, 80).Wait(500) -and $client.Connected) {
      $stream = $client.GetStream()
      $req = "GET /usage?$payload&t=$now&tz=$tz HTTP/1.0`r`nHost: puck`r`nConnection: close`r`n`r`n"
      $bytes = [System.Text.Encoding]::ASCII.GetBytes($req)
      $stream.Write($bytes, 0, $bytes.Length); $stream.Flush()
      $stream.ReadTimeout = 600
      $buf = New-Object byte[] 64
      $n = $stream.Read($buf, 0, $buf.Length)
      if ($n -gt 0 -and [System.Text.Encoding]::ASCII.GetString($buf, 0, $n) -match '^HTTP/1\.\d 200') { $ok = $true }
    }
  } catch { } finally { $client.Close() }
}

if ($ok) { $state.last = $now; $state.payload = $payload; $state.failUntil = 0 }
else { $state.failUntil = $now + 60; $state.ip = ''; $state.ipTime = 0 }
($state | ConvertTo-Json -Compress) | Set-Content -Path $statePath -Encoding ASCII
exit 0

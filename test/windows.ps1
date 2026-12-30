# Opens each page in a new tab of the real Artery window by typing its address, and closes the tab again. The local server of replay.mjs
# times them. Prints how long each took in ms, or "timeout". usage: windows.ps1 -Urls a,b -Rounds 3
param([string[]]$Urls, [int]$Rounds = 3, [int]$Limit = 15000, [string]$Exe = "$PSScriptRoot\..\dist\Artery.exe")
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$Urls = @($Urls -split ','); $server = ([uri]$Urls[0]).GetLeftPart('Authority')
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-windows.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$web = New-Object Net.WebClient
function Get-Times { @($web.DownloadString("$server/__times") | ConvertFrom-Json | ForEach-Object { $_ }) }
try {
  Start-App 'about:blank'; Start-Sleep 2
  for ($r = 0; $r -lt $Rounds; $r++) { foreach ($u in $Urls) {
    $null = $web.DownloadString("$server/__forget"); $n = @(Get-Times).Count
    [W]::Click($h, 235, 22); Start-Sleep -Milliseconds 600; [W]::Type($h, $u); Start-Sleep -Milliseconds 150; [W]::Key($h, 13)
    $clock = [Diagnostics.Stopwatch]::StartNew(); $t = @()
    while ($t.Count -le $n -and $clock.ElapsedMilliseconds -lt $Limit) { Start-Sleep -Milliseconds 100; $t = @(Get-Times) }
    if ($env:SHOTS) { [W]::Shot($h, "$env:SHOTS\w$r-$([array]::IndexOf($Urls, $u)).png") }
    "$u $(if ($t.Count -gt $n) { [int]$t[$n] } else { 'timeout' })"; [W]::Click($h, 413, 22); Start-Sleep -Milliseconds 700
  } }
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue }

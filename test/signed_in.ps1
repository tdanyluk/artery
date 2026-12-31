# Staying signed in after a restart: only when the user wants it, and nothing readable in the file.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8813)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$folder = "$env:TEMP\artery-in-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$env:ARTERY_SETTINGS = "$folder\settings.json"; [IO.File]::WriteAllText("$folder\settings.json", '{"stay_signed_in": true}')
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
# Closes the window as its own X does.
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(5000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/in"; Wait-Title 'a page signs in' 'I am nobody*' 12
  Start-Sleep 2; Close-App
  $file = "$folder\cookies.dat"; $there = Test-Path $file
  Check 'the cookies are kept' $there $file
  if ($there) { Check 'and cannot be read' ([Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($file)) -notmatch 'user|tester') "$((Get-Item $file).Length) bytes" }
  Start-App "http://127.0.0.1:$Port/who"; Wait-Title 'after a restart the page knows us, without the cookie for one session' 'I am user=tester - *' 12
  Close-App
  [IO.File]::WriteAllText("$folder\settings.json", '{"stay_signed_in": false}')
  Start-App "http://127.0.0.1:$Port/who"; Wait-Title 'switched off, it does not' 'I am nobody*' 12
  Start-Sleep 1; [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\settings.png")
  Close-App; Check 'and the file is gone' (!(Test-Path $file)) $file
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

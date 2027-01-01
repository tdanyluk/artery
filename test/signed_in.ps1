# Staying signed in after a restart, with nothing readable in the file, until the cookies are cleared.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8813)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$folder = "$env:TEMP\artery-in-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$env:ARTERY_SETTINGS = "$folder\settings.json"; [IO.File]::WriteAllText("$folder\settings.json", '{"stay_signed_in": false}')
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
  Start-App "http://127.0.0.1:$Port/keeps"; Wait-Title 'a page stores something' 'New here*' 12; Start-Sleep 16; Close-App
  $kept = "$file.pages"; Check 'which is kept, and cannot be read' ((Test-Path $kept) -and [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($kept)) -notmatch 'seen|127') $kept
  Start-App "http://127.0.0.1:$Port/keeps"; Wait-Title 'and there after a restart' 'Seen before*' 12; Close-App
  Start-App "http://127.0.0.1:$Port/who"; Wait-Title 'after a restart the page knows us, without the cookie for one session' 'I am user=tester - *' 12
  Start-Sleep 1; [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 400; [W]::Click($h, 272, 622); Start-Sleep -Milliseconds 400; [W]::Shot($h, "$Shots\settings.png")
  Check 'clearing the cookies asks first' (Test-Path $file) $file
  [W]::Click($h, 595, 622); Start-Sleep -Milliseconds 400; Check 'Cancel keeps them' (Test-Path $file) $file
  [W]::Click($h, 272, 622); Start-Sleep -Milliseconds 400; [W]::Click($h, 520, 622); Start-Sleep -Milliseconds 700
  Check 'Clear removes the files' (!(Test-Path $file) -and !(Test-Path $kept)) $file
  [W]::Click($h, 101, 61); Wait-Title 'and the page no longer knows us' 'I am nobody*' 8
  Close-App; Start-App "http://127.0.0.1:$Port/who"; Wait-Title 'also after a restart' 'I am nobody*' 12; Close-App
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

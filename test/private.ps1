# Private windows: they start signed out, leave the files alone, and go on when the window that opened them is closed.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8819)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0; $private = @()
$folder = "$env:TEMP\artery-private-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$env:ARTERY_SETTINGS = "$folder\settings.json"; [IO.File]::WriteAllText("$folder\settings.json", '{"keep_tabs": true}')
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(5000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
function Get-Files { (Get-ChildItem $folder -File | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" }) -join '; ' }
function Get-Private { Get-CimInstance Win32_Process -Filter "Name='Artery.exe'" | Where-Object { $_.ParentProcessId -eq $app.Id -and $_.CommandLine -like '*--private*' } }
function Wait-Private($n) { for ($i = 0; $i -lt 40; $i++) { $all = @(Get-Private); if ($all.Count -ge $n) { break }; Start-Sleep -Milliseconds 150 }; , $all }
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/in"; Wait-Title 'a page signs in' 'I am nobody*' 12; Start-Sleep 3; Close-App
  $before = Get-Files; Check 'cookies and tabs are kept' ($before -match 'cookies.dat' -and $before -match 'tabs.json') "$($before.Length) letters"
  Start-App "--private http://127.0.0.1:$Port/who"; Wait-Title 'a private window starts signed out and says what it is' 'I am nobody* - Artery (private)' 12
  Close-App; Start-App "--private http://127.0.0.1:$Port/in"; Wait-Title 'signing in there' 'I am nobody*' 12
  Start-Sleep 12; [W]::Shot($h, "$Shots\private.png"); Close-App
  Check 'leaves no trace in the files' ((Get-Files) -eq $before) $folder
  Start-App "http://127.0.0.1:$Port/who"; Wait-Title 'a normal window is still signed in' 'I am user=tester*' 12; Start-Sleep 1
  [W]::RightClick($h, 80, 22); Start-Sleep -Milliseconds 500; [W]::Click($h, 100, 155); $private = Wait-Private 1
  Check 'the menu of a tab opens a private window' ($private.Count -eq 1) "processes $($private.ProcessId)"
  $null = [Keys2]::Ctrl($h, 0x4E, $true); $private = Wait-Private 2; Check 'and so does Ctrl+Shift+N' ($private.Count -eq 2) "processes $($private.ProcessId)"
  Close-App; Start-Sleep 1; Check 'which go on without the first' (@(Get-Process -Id $private.ProcessId -ErrorAction SilentlyContinue).Count -eq 2) 'closed the first one'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  if ($private.Count) { Stop-Process -Id $private.ProcessId -Force -ErrorAction SilentlyContinue }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

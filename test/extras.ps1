# The shield, the reading view, the private window's button and the window for agents, in the real window.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8831)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0; $private = @()
$folder = "$env:TEMP\artery-extras-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$settings = "$folder\settings.json"; $env:ARTERY_SETTINGS = $settings; $address = "$settings.agent"; if ($settings -like '*settings.json') { $address = "$folder\agent-address.txt" }
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\extras.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
function Press($x, $wait = 400) { [W]::Click($h, $x, 61); Start-Sleep -Milliseconds $wait }
function Shot($name) { [W]::Shot($h, "$Shots\extras-$name.png") }
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(5000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
$shield = 1023; $reader = 1061; $newprivate = 1099; $gear = 1177
try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'adverts are hidden from the start' 'clean page*' 15; Start-Sleep -Milliseconds 500; Shot 'clean'
  Press $shield; Shot 'shield'; [W]::Click($h, 960, 112); Wait-Title 'the shield lets this site have them' 'adverts page*'; Start-Sleep -Milliseconds 600; Shot 'adverts'
  Press $shield; [W]::Click($h, 960, 112); Wait-Title 'and blocks them again' 'clean page*'
  Press $shield; [W]::Click($h, 960, 144); Wait-Title 'or everywhere' 'adverts page*'
  Check 'the settings say so too' ((Get-Content $settings -Raw) -match '"block_adverts": false') $settings
  Press $shield; [W]::Click($h, 960, 112); Wait-Title 'and nowhere' 'clean page*'; Start-Sleep -Milliseconds 500
  [W]::Wheel($h, 400, 500, -240); Start-Sleep -Milliseconds 700; $app.Refresh(); $at = $app.MainWindowTitle
  Press $reader; Wait-Title 'the reading view' 'clean reader 0*'; Start-Sleep -Milliseconds 700; Shot 'reader'
  Press $reader; Wait-Title 'and back, where the page was' $at; Start-Sleep -Milliseconds 300
  [W]::Click($h, 300, 61); Start-Sleep -Milliseconds 200; [W]::Type($h, "$base/short"); [W]::Key($h, 13); Wait-Title 'a page without an article' 'short*'; Start-Sleep -Milliseconds 400; Press $reader 700; Shot 'no-article'
  Press $gear; Shot 'settings'; [W]::Wheel($h, 600, 500, -1200); Start-Sleep -Milliseconds 700; Shot 'agents-off'
  Press $gear; $null = Press $newprivate; for ($i = 0; $i -lt 30 -and !$private.Count; $i++) { $private = @(Find-Private); Start-Sleep -Milliseconds 150 }; Check 'the button opens a private window' ($private.Count -eq 1) "processes $private"
  Close-App
  Start-App "--agents $base/"; Wait-Title 'the window for agents' '* - Artery for agents*' 12; Start-Sleep 1; Check 'has no address while agents may use nothing' (!(Test-Path $address)) $address; Close-App
  $now = Get-Content $settings -Raw | ConvertFrom-Json; $now.agents = 'private'; [IO.File]::WriteAllText($settings, ($now | ConvertTo-Json -Depth 9))
  Start-App "--agents $base/"; Wait-Title 'when they may use a private window' 'clean page* - Artery for agents*' 12; Start-Sleep 1; Press $gear; [W]::Wheel($h, 600, 500, -1200); Start-Sleep -Milliseconds 700; Shot 'agents-own'; Press $gear
  Check 'it has one, for this user only' ((Get-Content $address -Raw) -match '^ws://127\.0\.0\.1:\d+/\?token=\S{20,}$' -and ($env:ARTERY_LINUX -or (Get-Acl $address).Access.Count -eq 1)) $address
  if (!$env:ARTERY_LINUX) { $env:ELECTRON_RUN_AS_NODE = '1'; & "$env:LOCALAPPDATA\Programs\Microsoft VS Code\Code.exe" "$PSScriptRoot\agent.mjs" $address "$base/" | ForEach-Object { if ($_ -like 'FAIL*') { $script:fails++ }; $_ }; Remove-Item Env:ELECTRON_RUN_AS_NODE; Start-Sleep -Milliseconds 800; Shot 'agents-tabs' }
  Close-App; Check 'and it is gone with the window' (!(Test-Path $address)) $address
  Start-App "$base/"; Wait-Title 'the usual window' 'clean page*' 12; Start-Sleep 1; Check 'stays closed to them' (!(Test-Path $address)) 'agents: private'; Close-App
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  if ($private.Count) { Stop-Private $private }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

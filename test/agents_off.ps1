# Agents shut out of a usual window while it runs: another engine, another colour, the same tabs, still signed in.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8839)
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\win.ps1"; $script:fails = 0
$dir = "$env:TEMP\artery-agents-off"; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $dir
$env:ARTERY_SETTINGS = "$dir\settings.json"; [IO.File]::WriteAllText("$dir\settings.json", '{"agents": "all"}')
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
function Get-Engine { @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($app.Id)" | Where-Object { $_.CommandLine -like '*--cdp*' })[0] }
function Press-Switch($switch) { [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 400; [W]::Wheel($h, 600, 500, -2400); Start-Sleep -Milliseconds 700; [W]::Shot($h, "$Shots\agents-switch.png"); [W]::Click($h, 228, $switch) }
$off = 479; $on = 400 # where the checkbox is once the settings are scrolled to their end: less room when the address is there
try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/in"; Wait-Title 'a page signs in' 'I am nobody*' 20; Start-Sleep 2
  $old = Get-Engine; $open = [W]::Color($h, 700, 8)
  Check 'agents may come' ($old.CommandLine -like '*--shared*') $open
  Press-Switch $on; $left = 0; for ($i = 0; $i -lt 50; $i++) { $left = @(Find-Left $old.ProcessId | Where-Object { $_ }).Count; if (!$left) { break }; Start-Sleep -Milliseconds 100 }
  Check 'their engine ends' ($left -eq 0) "$($i * 100) ms"; Start-Sleep 2; $new = Get-Engine; $shut = [W]::Color($h, 700, 8); [W]::Shot($h, "$Shots\agents-shut.png")
  Check 'the next one is for the window alone' ($new -and $new.CommandLine -notlike '*--shared*') $new.ProcessId
  Check 'the window changes its colour' ($shut -ne $open) "$open, then $shut"
  Check 'the settings know' ((Get-Content $env:ARTERY_SETTINGS -Raw) -match '"agents": "off"') ''
  [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 400; Wait-Title 'the page is back, signed in, with the cookie for this session' 'I am *user=tester*once=1*' 10
  Press-Switch $off; Start-Sleep 4; $again = Get-Engine; Check 'and they may come again' ($again.CommandLine -like '*--shared*' -and [W]::Color($h, 700, 8) -eq $open) $again.ProcessId
  $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); Check 'the window closes' ($app.WaitForExit(6000)) $app.Id
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Start-Sleep 1; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails

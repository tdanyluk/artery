# Tests the setup file: installing, updating while settings and unknown files stay, a damaged file, and removing.
# It is the test version, another app for Windows, in a folder of its own. usage: python installer/package.py --test; setup.ps1
param([string]$Setup = "$PSScriptRoot\..\.work\ArterySetup-test.exe", [string]$Shots = "$PSScriptRoot\shots")
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\win.ps1"; $script:fails = 0
$to = "$env:TEMP\artery setup test"; Remove-Item $to -Recurse -Force -ErrorAction SilentlyContinue
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*'
function Check($what, $good) { if ($good) { "PASS $what" } else { $script:fails++; "FAIL $what" } }
function Run($exe, $words) { $sw = [Diagnostics.Stopwatch]::StartNew(); $p = Start-Process $exe -ArgumentList $words -PassThru -Wait; $script:ms = $sw.ElapsedMilliseconds; $p.ExitCode }
$quiet = "--quiet --folder `"$to`""
try {
  Check 'installs' ((Run $Setup $quiet) -eq 0); "INFO installed in $ms ms"
  Check 'the browser, the engine and the video part are there' ((Test-Path "$to\Artery.exe") -and (Test-Path "$to\engine\blood-browser.exe") -and (Test-Path "$to\ffmpeg\avcodec-63.dll"))
  Check 'so are the reading view and the list of adverts' ((Test-Path "$to\reader\view.js") -and (Test-Path "$to\reader\Readability.js") -and (Test-Path "$to\engine\adverts.txt"))
  Check 'no settings come with it' (!(Test-Path "$to\settings.json"))
  $same = (Get-FileHash "$to\engine\blood-browser.exe").Hash -eq (Get-FileHash "$PSScriptRoot\..\dist\engine\blood-browser.exe").Hash
  Check 'the engine is the same, byte for byte' $same
  Check 'Windows lists it' ((Get-ItemProperty $key | Where-Object DisplayName -eq 'Artery Test').InstallLocation -eq $to)
  [IO.File]::WriteAllText("$to\settings.json", '{"home":"mine"}'); [IO.File]::WriteAllText("$to\Artery.exe", 'old')
  [IO.File]::WriteAllText("$to\tabs.json", 'mine'); [IO.File]::WriteAllText("$to\cookies.dat", 'mine')
  $null = New-Item -ItemType Directory "$to\cache"; foreach ($f in 'cookies.dat.pages', 'cookies.dat.databases', 'cache\1.response') { [IO.File]::WriteAllText("$to\$f", 'mine') }
  Check 'updates' ((Run $Setup $quiet) -eq 0); "INFO updated in $ms ms"
  Check 'the program is new and the settings stayed' (((Get-Item "$to\Artery.exe").Length -gt 1MB) -and (Get-Content "$to\settings.json" -Raw) -like '*mine*')
  Check 'so did the tabs and the cookies' ((Test-Path "$to\tabs.json") -and (Test-Path "$to\cookies.dat"))
  Check 'and what sites and the cache keep' ((Test-Path "$to\cookies.dat.pages") -and (Test-Path "$to\cookies.dat.databases") -and (Test-Path "$to\cache\1.response"))
  Check 'nothing is left over' (!(Test-Path "$to\.setup-old") -and !(Test-Path "$to\.setup-new"))
  # A setup file with a wrong byte in it changes nothing.
  $bytes = [IO.File]::ReadAllBytes($Setup); $bytes[$bytes.Length - 3000000] = $bytes[$bytes.Length - 3000000] -bxor 255; $bad = "$env:TEMP\artery-setup-damaged.exe"
  [IO.File]::WriteAllBytes($bad, $bytes); $was = (Get-Item "$to\Artery.exe").LastWriteTime
  Check 'a damaged one refuses, and the installed one stays' (((Run $bad $quiet) -ne 0) -and (Get-Item "$to\Artery.exe").LastWriteTime -eq $was); Remove-Item $bad
  if ($env:ARTERY_SHOWN) { # Its window can't be hidden.
    $app = Start-Process $Setup -ArgumentList "--folder `"$to`"" -PassThru
    for ($i = 0; $i -lt 60 -and $app.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 20; $app.Refresh() }
    Start-Sleep -Milliseconds 450; if (!$app.HasExited) { [W]::Shot($app.MainWindowHandle, "$Shots\setup.png") }
    Check 'with its window it closes by itself when done' ($app.WaitForExit(20000) -and $app.ExitCode -eq 0)
  }
  Check 'removes' ((Run "$to\uninstall.exe" '--quiet') -eq 0)
  # The test version writes opened.txt instead of opening the browser.
  Check 'only the settings and tabs are left, nothing of sites' ((@(Get-ChildItem $to -Recurse -File | Where-Object Name -ne 'opened.txt').Name -join ',') -eq 'settings.json,tabs.json' -and !(Test-Path "$to\cache"))
  Check 'and Windows forgot it' (!(Get-ItemProperty $key | Where-Object DisplayName -eq 'Artery Test'))
  "$script:fails failed"
} finally { Remove-Item $to -Recurse -Force -ErrorAction SilentlyContinue }

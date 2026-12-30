# Clicks between pages of telex.hu in the real window: sections, articles, Back and Forward. Needs the internet.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots")
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0; $env:ARTERY_SETTINGS = "$env:TEMP\artery-test-telex.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$menu = @{ belfold = 407; kulfold = 476; gazdasag = 550; elet = 664; techtud = 724; english = 793 } # where the links are, at y 209

function Test-Window { $app.Refresh(); if ($app.HasExited) { 'FAIL the window is gone'; exit 1 }; if ([W]::Color($h, 5, 5) -eq '0,0,0' -and [W]::Hidden($h)) { 'NOTE the window is minimised, so nothing can be measured'; exit 1 } }
function Test-Clicks($what, [scriptblock]$do, $goal = '') {
  if (!(Wait-Page)) { "NOTE before ${what}: Telex isn't drawn, or its cookie window is open" }
  Test-Window; $app.Refresh(); $old = $app.MainWindowTitle; $file = $what -replace '\W+', '-'
  [W]::Watch($h, "$Shots\telex-$file-empty.png"); $sw = [Diagnostics.Stopwatch]::StartNew(); & $do; $clicked = $sw.ElapsedMilliseconds
  while ($sw.ElapsedMilliseconds -lt $clicked + 9000) { $app.Refresh(); $now = $app.MainWindowTitle
    if ($now -like 'Telex*' -and $(if ($goal) { $now -match $goal } else { $now -ne $old })) { break }; Start-Sleep -Milliseconds 30 }
  $took = $sw.ElapsedMilliseconds - $clicked; Start-Sleep -Milliseconds 700; $seen = [W]::Watched(); [W]::Shot($h, "$Shots\telex-$file.png")
  if ($took -lt 9000) { "PASS ${what}: '$now' $took ms after the last click" } else { $script:fails++; "FAIL ${what}: still '$now' after 9 s" }
  if ([W]::Empties -eq 0) { "PASS ${what}: never empty" } else { $script:fails++; "FAIL ${what}: $seen" }
}
# The dark blue of the page's head, so Telex is drawn and its cookie window isn't in the way.
function Wait-Page { for ($i = 0; $i -lt 100; $i++) { if ([W]::Color($h, 300, 209) -eq '16,51,83') { return $true }; Start-Sleep -Milliseconds 100 }; return $false }
# Opens the cookie window's options, scrolls down in them and refuses everything. Never accepts anything.
function Deny-Cookies {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ([W]::Color($h, 230, 260) -ne '0,44,83' -or [W]::Color($h, 960, 300) -ne '0,44,83') { if ($sw.Elapsed.TotalSeconds -gt 25) { 'NOTE no cookie window came'; return }; Start-Sleep -Milliseconds 100 }
  Start-Sleep -Milliseconds 700; [W]::Click($h, 421, 86 + 492); Start-Sleep -Milliseconds 1800
  1..6 | ForEach-Object { [W]::Wheel($h, 600, 86 + 350, -120); Start-Sleep -Milliseconds 60 }
  Start-Sleep -Milliseconds 900; [W]::Shot($h, "$Shots\telex-cookies.png"); [W]::Click($h, 418, 86 + 337); Start-Sleep -Milliseconds 600
  # What the options window doesn't scroll any further, the page does.
  1..6 | ForEach-Object { [W]::Wheel($h, 600, 86 + 350, 120); Start-Sleep -Milliseconds 60 }
  if (Wait-Page) { "PASS cookies refused after scrolling in their window ($([int]$sw.Elapsed.TotalSeconds) s)" } else { $script:fails++; 'FAIL the cookie window is still open' }
}
function Click-Menu($name) { [W]::Click($h, $menu[$name], 209) }

try {
  Start-App 'https://telex.hu/'; Wait-Title 'Telex opens' 'Telex*' 20; [void](Wait-Page); Deny-Cookies; Start-Sleep 1
  Test-Clicks 'one section' { Click-Menu kulfold }
  Test-Clicks 'six quick sections' { foreach ($m in 'belfold', 'gazdasag', 'elet', 'techtud', 'belfold', 'english') { Click-Menu $m; Start-Sleep -Milliseconds 350 } } 'English|news'
  Test-Clicks 'an article' { [W]::Click($h, 250, 420) }
  Test-Clicks 'Back' { [W]::Click($h, 27, 61) }
  Test-Clicks 'quick Back' { 1..2 | ForEach-Object { [W]::Click($h, 27, 61); Start-Sleep -Milliseconds 250 } }
  Test-Clicks 'Forward' { [W]::Click($h, 64, 61) }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

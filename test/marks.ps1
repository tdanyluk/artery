# Tests bookmarks in the real window, with posted messages.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8793)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
function Marks { if (Test-Path $settings) { @((Get-Content $settings -Raw | ConvertFrom-Json).bookmarks) } }
function Wait-Marks($what, $n) { for ($i = 0; $i -lt 60; $i++) { if (@(Marks).Count -eq $n) { "PASS $what"; return }; Start-Sleep -Milliseconds 50 }; $script:fails++; "FAIL ${what}: $(@(Marks).Count) bookmarks" }
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
try {
  Start-Sleep -Milliseconds 700; Start-App "$base/links"
  Wait-Title 'start page' 'Links*' 20; Start-Sleep -Milliseconds 300
  $star = 1200 - 8 - 17 - 38
  [W]::Click($h, $star, 61); Wait-Marks 'the star adds a bookmark' 1; Start-Sleep -Milliseconds 500
  # The bar moves the page down by 32 points: a click still lands on what is there.
  [W]::Click($h, 150, 86 + 32 + 80); Wait-Title 'link works below the bookmarks bar' 'Page two*'; Start-Sleep -Milliseconds 400
  [W]::Click($h, $star, 61); Wait-Marks 'a second bookmark' 2; Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\marks-1.png")
  [W]::Click($h, 80, 86 + 14); Wait-Title 'clicking a bookmark opens it' 'Links*'; Start-Sleep -Milliseconds 300
  [W]::RightClick($h, 240, 86 + 14); Wait-Marks 'right-clicking removes it' 1
  # Another window changed the file meanwhile: its bookmark stays.
  $s = Get-Content $settings -Raw | ConvertFrom-Json; $s.bookmarks = @($s.bookmarks) + [pscustomobject]@{ title = 'Elsewhere'; url = "$base/two" }
  [IO.File]::WriteAllText($settings, ($s | ConvertTo-Json -Depth 5)); [W]::RightClick($h, 139, 61); Start-Sleep -Milliseconds 400
  Wait-Marks 'a bookmark added elsewhere is kept' 2
  [W]::Click($h, 192 + 8, 22); if ($app.WaitForExit(4000)) { } else { [W]::Click($h, 192, 22); $null = $app.WaitForExit(4000) }
  if (!$app.HasExited) { Stop-Process -Id $app.Id -Force; $app.WaitForExit() }
  Start-App; Wait-Title 'next start' 'Links*' 20; [W]::Click($h, 240, 86 + 14); Wait-Title 'bookmarks are there after a restart' 'Page two*'
  Start-Sleep -Milliseconds 400; [W]::Shot($h, "$Shots\marks-2.png")
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

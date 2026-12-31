# Tests the favorites in the real window, with posted messages.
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
  $star = 1098; $list = 1139
  [W]::Click($h, $star, 61); Wait-Marks 'the star adds a favorite' 1; Start-Sleep -Milliseconds 300
  [W]::Click($h, 150, 86 + 80); Wait-Title 'link works' 'Page two*'; Start-Sleep -Milliseconds 400
  [W]::Click($h, $star, 61); Wait-Marks 'a second favorite' 2
  [W]::Click($h, $list, 61); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\marks-1.png")
  # The first line of the list is at 105, the next one 34 lower.
  [W]::Click($h, 900, 105); Wait-Title 'clicking a favorite opens it' 'Links*'; Start-Sleep -Milliseconds 300
  [W]::Click($h, $list, 61); Start-Sleep -Milliseconds 200; [W]::Click($h, 1135, 105); Start-Sleep -Milliseconds 300; [W]::Type($h, 'Better name'); [W]::Shot($h, "$Shots\marks-3.png"); [W]::Key($h, 13); Start-Sleep -Milliseconds 400
  if (@(Marks)[0].title -eq 'Better name') { 'PASS a favorite gets another name' } else { $script:fails++; "FAIL the name is '$(@(Marks)[0].title)'" }
  [W]::Click($h, 1167, 139); Wait-Marks 'the bin removes the second' 1; [W]::Key($h, 27); Start-Sleep -Milliseconds 200
  # Another window changed the file meanwhile: its bookmark stays.
  $s = Get-Content $settings -Raw | ConvertFrom-Json; $s.bookmarks = @($s.bookmarks) + [pscustomobject]@{ title = 'Elsewhere'; url = "$base/two" }
  [IO.File]::WriteAllText($settings, ($s | ConvertTo-Json -Depth 5)); [W]::RightClick($h, 139, 61); Start-Sleep -Milliseconds 400; [W]::Click($h, 200, 101); Start-Sleep -Milliseconds 400
  Wait-Marks 'a favorite added elsewhere is kept' 2
  [W]::Click($h, 192 + 8, 22); if ($app.WaitForExit(4000)) { } else { [W]::Click($h, 192, 22); $null = $app.WaitForExit(4000) }
  if (!$app.HasExited) { Stop-Process -Id $app.Id -Force; $app.WaitForExit() }
  Start-App; Wait-Title 'next start' 'Links*' 20; [W]::Click($h, $list, 61); Start-Sleep -Milliseconds 300; [W]::Click($h, 900, 139); Wait-Title 'favorites are there after a restart' 'Page two*'
  Start-Sleep -Milliseconds 400; [W]::Shot($h, "$Shots\marks-2.png")
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

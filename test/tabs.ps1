# Tests tabs and the homepage button in the real window, with posted messages.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8792)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
try {
  Start-Sleep -Milliseconds 700; Start-App "$base/links"
  Wait-Title 'start page' 'Links*' 20; Start-Sleep -Milliseconds 400
  [W]::Click($h, 150, 86 + 80); Wait-Title 'link opens a new tab' 'Page two*'; Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\tabs-1.png")
  [W]::Click($h, 100, 20); Wait-Title 'first tab is still there' 'Links*'; Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\tabs-2.png")
  [W]::Click($h, 150, 86 + 165); Wait-Title 'script opens a tab' 'Page two*'; Start-Sleep -Milliseconds 300
  [W]::Click($h, 645 + 22, 22); Wait-Title 'plus opens an empty tab' 'Artery'; Start-Sleep -Milliseconds 400; [W]::Shot($h, "$Shots\tabs-3.png")
  [W]::Type($h, "127.0.0.1:$Port/"); [W]::Key($h, 13); Wait-Title 'typing works at once in a new tab' 'Page one*'; Start-Sleep -Milliseconds 400
  [W]::RightClick($h, 139, 61); Start-Sleep -Milliseconds 400; [W]::Click($h, 200, 101); Start-Sleep -Milliseconds 400
  if ((Test-Path $settings) -and (Get-Content $settings -Raw) -match [regex]::Escape("$base/")) { 'PASS the menu of the icon saves the homepage' } else { $script:fails++; 'FAIL the homepage was not saved' }
  [W]::Click($h, 100, 20); Wait-Title 'back to the first tab' 'Links*'; [W]::Click($h, 139, 61); Wait-Title 'icon opens the homepage' 'Page one*'
  [W]::Shot($h, "$Shots\tabs-4.png")
  1..3 | ForEach-Object { [W]::Click($h, 201, 22); Start-Sleep -Milliseconds 500 }; $app.Refresh()
  if (!$app.HasExited) { 'PASS closing three tabs leaves one' } else { $script:fails++; 'FAIL the window closed too early' }
  [W]::Burst($h, 235, 22, "$base/two"); Wait-Title 'an address typed at once in a new tab opens' 'Page two*'; [W]::Click($h, 201, 22); Start-Sleep -Milliseconds 500
  [W]::Click($h, 201, 22); if ($app.WaitForExit(4000)) { 'PASS closing the last tab closes the window' } else { $script:fails++; 'FAIL the window is still open' }
  Start-App; Wait-Title 'next start opens the homepage' 'Page one*' 20
  [W]::Burst($h, 235, 22, "$base/stay"); Wait-Title 'a third page' 'Stay*'; Start-Sleep -Milliseconds 400
  [W]::Click($h, 400, 300); Wait-Title 'going back from the first page of a tab changes nothing' 'Still here*'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

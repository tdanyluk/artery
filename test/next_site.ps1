# Opens live sites one after the other in one tab of the real window: does the next page come? Needs the internet.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe")
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\win.ps1"; $script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-next-site.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
try { Start-App 'https://www.youtube.com/'; Wait-Title 'youtube' '*YouTube*' 10; Start-Sleep 3
  foreach ($s in @(@('en.wikipedia.org/wiki/Main_Page', '*Wikipedia*'), @('github.com', '*GitHub*'), @('edition.cnn.com', '*CNN*'), @('en.wikipedia.org/wiki/Hungary', '*Hungary*'))) {
    [W]::Click($h, 600, 61); Start-Sleep -Milliseconds 250; [W]::Type($h, $s[0]); [W]::Key($h, 13); Wait-Title $s[0] $s[1] 10; Start-Sleep 2 }
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue }
"$script:fails failed"

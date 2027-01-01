# Refuses the cookies of telex.hu once, then starts twice more: it must not ask again, and the cache must help. Needs the internet.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots")
$ErrorActionPreference = 'Stop'
# The helpers of telex.ps1: everything before its own steps.
$text = [IO.File]::ReadAllText("$PSScriptRoot\telex.ps1"); $text = $text.Substring($text.IndexOf('. "$PSScriptRoot'), $text.IndexOf("`ntry {") - $text.IndexOf('. "$PSScriptRoot'))
Invoke-Expression ($text -replace '\$PSScriptRoot', $PSScriptRoot)
$folder = "$env:TEMP\artery-telex-again"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$env:ARTERY_SETTINGS = "$folder\settings.json"
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(6000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
function Show-Cache { $f = @(Get-ChildItem "$folder\cache" -Filter *.response -ErrorAction SilentlyContinue); "INFO cache: $($f.Count) files, $([math]::Round(($f | Measure-Object Length -Sum).Sum / 1MB, 1)) MB" }
try {
  Start-App 'https://telex.hu/'; Wait-Title 'Telex opens' 'Telex*' 20; [void](Wait-Page); Deny-Cookies; Start-Sleep 4; Close-App; Show-Cache
  foreach ($n in 1, 2) {
    Start-App 'https://telex.hu/'; Wait-Title "start $($n + 1) opens it" 'Telex*' 20; $asked = $false
    for ($i = 0; $i -lt 150; $i++) { if (Test-Cookies) { $asked = $true; break }; Start-Sleep -Milliseconds 100 }
    [W]::Shot($h, "$Shots\telex-again-$n.png")
    if ($asked) { $script:fails++; "FAIL start $($n + 1) asks about cookies again" } else { "PASS start $($n + 1) doesn't ask about cookies" }
    Close-App; Show-Cache
  }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

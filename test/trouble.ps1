# Tests what happens when things go wrong, in the real window: a site that doesn't exist, an engine that is ended, and zoom.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8805)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Engine { $all = @(Get-Family); $top = $all | Where-Object Name -eq 'Artery'; $all | Where-Object { $_.Name -eq 'blood-browser' -and $_.Parent -eq $top.Id } }
function Check($what, $ok) { if ($ok) { "PASS $what" } else { "FAIL $what"; $script:fails++ } }
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:1/nothing-here"
  Start-Sleep 3; [W]::Shot($h, "$Shots\trouble-refused.png")
  Stop-Process -Id $app.Id -Force; $app.WaitForExit()
  Start-App "http://127.0.0.1:$Port/bar?light"
  Wait-Title 'the page opens' '0 heard 0*' 12
  Start-Sleep 1
  $old = Engine; Check 'one engine runs' ($old -and @($old).Count -eq 1)
  # This test's own engine: it is a child of the window started above.
  Stop-One $old.Id
  Start-Sleep 4
  $new = Engine; Check 'another engine took its place' ($new -and $new.Id -ne $old.Id)
  [W]::Wheel($h, 500, 400, -120)
  Wait-Title 'and the page is back and scrolls' '[1-9]* heard 0*' 8
  [W]::Shot($h, "$Shots\trouble-back.png")
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }

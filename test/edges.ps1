# Scrolls a page with videos that lie between rows of pixels, and looks for black lines around them: edges.cs. As the page
# comes, smaller, larger, and in a window of odd size.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8821)
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\ctrl.ps1"; $MoreCode += "`n" + (Get-Content -Raw "$PSScriptRoot\edges.cs"); . "$PSScriptRoot\win.ps1"; $script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\media.py`"", $Port -PassThru -WindowStyle Hidden

function Test-Edges($name) {
  $k = [W]::GetDpiForWindow($h) / 96; $r = New-Object W+R; $null = [W]::GetClientRect($h, [ref]$r)
  [Edges]::Start($h, $r.Ri, $r.B, [int](90 * $k), [int](60 * $k), [int](420 * $k))
  foreach ($way in -1, 1, -1, 1, -1, 1) { 1..8 | ForEach-Object { [W]::Wheel($h, 800, 400, 37 * $way); Start-Sleep -Milliseconds 90 } }
  [Edges]::Stop(); if ([Edges]::First) { [Edges]::First.Save("$Shots\edges-bad-$name.png") }; [W]::Shot($h, "$Shots\edges-$name.png")
  $ok = [Edges]::Bad -eq 0 -and [Edges]::Looks -gt 15; if (!$ok) { $script:fails++ }
  "$(if ($ok) { 'PASS' } else { 'FAIL' }) no black lines around videos, $name ($([Edges]::Bad) of $([Edges]::Looks) pictures had some)"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/edges"; Wait-Title 'videos play' 'Playing*' 20; Start-Sleep 2
  Test-Edges 'as it comes'
  [Keys2]::Ctrl($h, 0x6D); Start-Sleep 2; Test-Edges 'smaller'
  [Keys2]::Ctrl($h, 0x30); [Keys2]::Ctrl($h, 0x6B); Start-Sleep 2; Test-Edges 'larger'
  [Edges]::Resize($h, 1537, 1011); Start-Sleep 2; Test-Edges 'odd window'
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails

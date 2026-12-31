# A download, and a file given to a page, in the real window. No dialog opens: the file to choose is set beforehand.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8809)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$folder = "$env:TEMP\artery-files-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
[IO.File]::WriteAllText("$folder\note.txt", 'hello'); $env:ARTERY_DOWNLOADS = $folder; $env:ARTERY_CHOOSE = "$folder\note.txt"
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/files"; Wait-Title 'the page opens' 'Files*' 12
  Start-Sleep 1; [W]::Click($h, 100, 114)
  $pdf = "$folder\Files.pdf"; $got = "$folder\report.bin"; for ($i = 0; $i -lt 50 -and !(Test-Path $got); $i++) { Start-Sleep -Milliseconds 100 }
  Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\files-download.png")
  $size = if (Test-Path $got) { (Get-Item $got).Length } else { -1 }
  Check 'a download arrives whole' ($size -eq 280000) "$size bytes"
  $mark = Get-Content $got -Stream Zone.Identifier -ErrorAction SilentlyContinue
  if (!$env:ARTERY_LINUX) { Check 'Windows knows it came from the internet' ("$mark" -like '*ZoneId=3*') "$mark" }
  # The list of downloads has the keyboard until it is closed.
  [W]::Key($h, 27); Start-Sleep -Milliseconds 300; $null = [Keys2]::Ctrl($h, 0x50); for ($i = 0; $i -lt 50 -and !(Test-Path $pdf); $i++) { Start-Sleep -Milliseconds 100 }
  Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\files-pdf.png")
  $start = if (Test-Path $pdf) { [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($pdf), 0, 5) } else { 'nothing' }
  Check 'Ctrl+P saves the page as PDF' ($start -eq '%PDF-') $start
  [W]::Key($h, 27); Start-Sleep -Milliseconds 300; [W]::Click($h, 100, 194); Wait-Title 'a chosen file reaches the page' 'got note.txt 5 hello*'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS, $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

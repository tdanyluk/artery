# A page's own controls over a playing video, in the page and in a frame: a solid bar hides the picture, a half-transparent
# one lets it shine through. Needs the ffmpeg folder next to the program.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8807)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\media.py`"", $Port -PassThru -WindowStyle Hidden
$TOP = 86
function Test-That($what, $ok, $why) { if ($ok) { "PASS $what ($why)" } else { $script:fails++; "FAIL $what ($why)" } }
function Moves($x, $y) { [int]([W]::Rate($h, $x, $TOP + $y, 1200) -replace ' .*') }

# The video's corner is at x, y.
function Test-Player($name, $x, $y) {
  Start-Sleep -Milliseconds 800; [W]::Shot($h, "$Shots\player-$name.png")
  $free = Moves ($x + 400) ($y + 220)
  Test-That "$name`: the picture moves" ($free -ge 10) "$free pictures/s"
  $c = [W]::Color($h, $x + 80, $TOP + $y + 220); $n = Moves ($x + 80) ($y + 220)
  Test-That "$name`: a solid bar hides it" ($c -eq '0,200,0' -and $n -le 1) "colour $c, $n changes/s"
  $c = [W]::Color($h, $x + 240, $TOP + $y + 220); $n = Moves ($x + 240) ($y + 220); $r, $g, $b = $c -split ',' | ForEach-Object { [int]$_ }
  Test-That "$name`: it shines through a half-transparent one" ($r -ge 115 -and $g -le 140 -and $b -le 140 -and $n -ge 10) "colour $c, $n pictures/s"
}
function Close-App { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force } }

try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/player"; Wait-Title 'a player opens' 'Playing*' 20
  Test-Player 'page' 0 0
  [W]::Click($h, 80, $TOP + 220); Wait-Title 'page: its bar can be clicked' 'Bar*'
  Close-App
  Start-App "http://127.0.0.1:$Port/frame"; Wait-Title 'a player in a frame opens' 'Playing*' 20
  Test-Player 'frame' 100 60
} finally { Close-App; Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails

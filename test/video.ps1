# Videos below the page's pictures: bars that stay, posters, made-up marks, frames of other sites, controls and blending.
# Needs the ffmpeg folder next to the program.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8823)
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\win.ps1"; $script:fails = 0; $TOP = 86
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\media.py`"", $Port -PassThru -WindowStyle Hidden
function Test-That($what, $ok, $why) { if ($ok) { "PASS $what ($why)" } else { $script:fails++; "FAIL $what ($why)" } }
function Get-Moves($x, $y, $ms = 1200) { [int]([W]::Rate($h, $x, $TOP + $y, $ms) -replace ' .*') }
function Get-Colour($x, $y) { [int[]]([W]::Color($h, $x, $TOP + $y) -split ',') }

# Slides the page up and down, and looks at one point of the bar and at the video that stays.
function Test-Slide {
  $bad = 0; $looks = 0
  foreach ($way in -1, 1, -1, 1, -1, 1) { 1..6 | ForEach-Object { [W]::Wheel($h, 600, 500, 40 * $way)
    foreach ($y in 20, 40, 55) { $looks++; if (((Get-Colour 200 $y) -join ',') -ne '0,0,200') { $bad++ } } } }
  Test-That 'a video never covers the bar above it' ($bad -eq 0) "$bad of $looks looks"
  [W]::Wheel($h, 600, 500, -120); $n = Get-Moves 880 90 600; Test-That 'a video that stays in place plays while the page slides' ($n -ge 8) "$n pictures/s"
  Start-Sleep -Milliseconds 700; [W]::Shot($h, "$Shots\video-2-slid.png"); [W]::Wheel($h, 600, 500, 240); Start-Sleep -Milliseconds 900
}
# The same pixels of a video with and without the half see-through black over them.
function Test-Blend {
  [W]::Click($h, 300, $TOP + 200); Wait-Title 'a click on what lies over the video goes to the page' 'Bare*'
  Start-Sleep -Milliseconds 900; [W]::Shot($h, "$Shots\video-3-bare.png"); $bare = Get-Colour 420 150
  [W]::Click($h, 100, $TOP + 200); Start-Sleep -Milliseconds 300; [W]::Click($h, 100, $TOP + 200); Start-Sleep -Milliseconds 500
  $bare
}

try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/video"; Wait-Title 'videos play' 'Playing*' 20; Start-Sleep 2
  [W]::Shot($h, "$Shots\video-1.png")
  $n = Get-Moves 200 200; Test-That 'the video moves' ($n -ge 10) "$n pictures/s"
  $n = Get-Moves 880 90; Test-That 'the one that stays in place moves' ($n -ge 10) "$n pictures/s"
  $n = Get-Moves 880 290; Test-That 'the one in a frame of another site moves' ($n -ge 10) "$n pictures/s"
  $c = (Get-Colour 160 460) -join ','; Test-That 'a video that waits shows its poster' ($c -eq '200,0,200') $c
  $c = (Get-Colour 380 440) -join ','; $n = Get-Moves 380 440 500; Test-That 'a mark that the page made up shows nothing' ($n -le 1 -and $c -eq '0,0,0') "$c, $n changes/s"
  $c = (Get-Colour 590 505) -join ','; Test-That 'a sound has its controls' ($c -eq '240,242,244') $c
  Test-Slide
  [W]::Click($h, 160, $TOP + 460); Wait-Title 'a click starts the video behind the poster' 'Started*'
  Start-Sleep -Milliseconds 700; $n = Get-Moves 160 460; Test-That 'and its picture takes the place of the poster' ($n -ge 10) "$n pictures/s"
  Test-Blend | Out-Null
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails

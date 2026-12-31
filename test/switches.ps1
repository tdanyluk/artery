# Switches photos, audio, video and scripts off and on in the real window's settings, and looks at what the page then gets.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8798)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\switches.py`"", $Port -PassThru -WindowStyle Hidden

# Reloads the page and checks what it reported since: "load" and "playing", or "error" for what is off.
function Test-Page($what, $photo, $audio, $video) {
  $skip = @((Invoke-RestMethod "$base/log") -split "`n").Count; [W]::Click($h, 101, 61)
  $want = "photo-$photo", "audio-$audio", "video-$video"; $missing = $want
  for ($i = 0; $i -lt 120 -and $missing; $i++) { Start-Sleep -Milliseconds 50; $log = @((Invoke-RestMethod "$base/log") -split "`n" | Select-Object -Skip $skip); $missing = @($want | Where-Object { $log -notcontains "/say?$_" }) }
  $asked = @(@{ '/photo.png' = $photo; '/audio.mp4' = $audio; '/video.mp4' = $video }.GetEnumerator() | Where-Object { $_.Value -eq 'error' -and $log -contains $_.Key } | ForEach-Object Key)
  if (!$missing -and !$asked) { "PASS $what" } else { $script:fails++; "FAIL ${what}: missing $missing; asked for $asked; saw $($log -join ' ')" }
}
function Switch-At($y) { [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\switches.png"); [W]::Click($h, 227, $y); Start-Sleep -Milliseconds 300; [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 300 }

# With scripts off the page and its frame report nothing, and the page's part for that case is loaded.
function Test-NoScripts {
  $skip = @((Invoke-RestMethod "$base/log") -split "`n").Count; [W]::Click($h, 101, 61); Start-Sleep -Milliseconds 1500
  $log = @((Invoke-RestMethod "$base/log") -split "`n" | Select-Object -Skip $skip); $ran = @($log | Where-Object { $_ -like '/say*' })
  if (!$ran -and $log -contains '/noscript.png' -and $log -contains '/frame') { 'PASS scripts off' } else { $script:fails++; "FAIL scripts off: saw $($log -join ' ')" }
  $was = [W]::Color($h, 760, 520); [W]::RightClick($h, 700, 500); Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\switches-menu.png")
  if ([W]::Color($h, 760, 520) -ne $was) { 'PASS a right-click still opens our menu' } else { $script:fails++; 'FAIL a right-click opens no menu' }
  [W]::Key($h, 27); Start-Sleep -Milliseconds 300
}

$photos, $audio, $video, $scripts = 232, 277, 317, 357
# The Linux version has no FFmpeg yet.
$plays = if ($env:ARTERY_LINUX) { 'error' } else { 'playing' }
try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'the page opens' 'Switches*' 20; Start-Sleep -Milliseconds 500
  Test-Page 'everything on' load $plays $plays
  Switch-At $photos; Test-Page 'photos off' error $plays $plays
  Switch-At $audio; Test-Page 'audio off too' error error $plays
  Switch-At $video; Test-Page 'video off too' error error error
  $s = Get-Content $settings -Raw | ConvertFrom-Json
  if (!$s.photos -and !$s.audio -and !$s.video) { 'PASS the choices are saved' } else { $script:fails++; 'FAIL the choices are not saved' }
  [W]::TitleMenu($h, 1); Start-Sleep -Milliseconds 300; Test-Page 'photos on again from the title bar' load error error
  Switch-At $scripts; Test-NoScripts
  Switch-At $scripts; Test-Page 'scripts on again' load error error
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

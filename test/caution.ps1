# The warning at the first password box: it comes once, typing goes on, and it stays away after a restart.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8837)
$ErrorActionPreference = 'Stop'; . "$PSScriptRoot\win.ps1"
$dir = "$env:TEMP\artery-caution"; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $dir; $env:ARTERY_SETTINGS = "$dir\settings.json"
$html = '<title>Empty</title><body style="margin:0"><input id=n style="position:absolute;left:40px;top:300px;width:300px;height:30px"><input type=password style="position:absolute;left:40px;top:400px;width:300px;height:30px" oninput="document.title=\"Typed \"+this.value.length">'
[IO.File]::WriteAllText("$dir\index.html", $html.Replace('\"', "'")); New-Item -ItemType Directory -Force $Shots | Out-Null; $script:fails = 0
$site = Start-Process python -ArgumentList '-m', 'http.server', $Port, '--bind', '127.0.0.1', '--directory', "`"$dir`"" -PassThru -WindowStyle Hidden
function Check($name, $ok) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $name" }
function Shown { [W]::Color($h, 420, 120) -eq '32,36,44' }
try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/"; Wait-Title 'the page opens' 'Empty*' 20; Start-Sleep 1
  [W]::Click($h, 100, 86 + 315); Start-Sleep -Milliseconds 700; Check 'a usual box brings no warning' (!(Shown))
  [W]::Click($h, 100, 86 + 415); Start-Sleep 1; [W]::Shot($h, "$Shots\caution.png"); Check 'the password box does' (Shown)
  [W]::Type($h, 'abc'); Wait-Title 'typing goes on below it' 'Typed 3*'
  [W]::Key($h, 27); Start-Sleep -Milliseconds 700; Check 'Escape closes it' (!(Shown))
  [W]::Click($h, 100, 86 + 315); Start-Sleep -Milliseconds 300; [W]::Click($h, 100, 86 + 415); Start-Sleep -Milliseconds 700; Check 'it does not come twice' (!(Shown))
  Stop-Process -Id $app.Id -Force; Start-Sleep 1
  Start-App "http://127.0.0.1:$Port/"; Wait-Title 'Artery starts again' 'Empty*' 20; Start-Sleep 1; [W]::Click($h, 100, 86 + 415); Start-Sleep 1; Check 'nor after a restart' (!(Shown))
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Start-Sleep 1; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails

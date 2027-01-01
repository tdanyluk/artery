# One program per profile: a second start hands its address over and ends. Nothing is lost when the window closes or is killed.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8850)
$ErrorActionPreference = 'Stop'
$MoreCode = @'

public static class Stuck { [DllImport("ntdll.dll")] public static extern int NtSuspendProcess(IntPtr p); [DllImport("ntdll.dll")] public static extern int NtResumeProcess(IntPtr p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetDlgItemTextW(IntPtr h, int id, System.Text.StringBuilder to, int room);
  public static string Says(IntPtr h) { var s = new System.Text.StringBuilder(400); GetDlgItemTextW(h, 0xFFFF, s, 400); return s.ToString(); } }
'@
. "$PSScriptRoot\win.ps1"
$script:fails = 0; $script:mine = @(); $one = "http://127.0.0.1:$Port"; $two = "http://localhost:$Port"
$folder = "$env:TEMP\artery-one-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder, $Shots -Force
$env:ARTERY_SETTINGS = "$folder\settings.json"; [IO.File]::WriteAllText("$folder\settings.json", '{"keep_tabs": true}')
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(8000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
function Start-Mine($page) { Start-App $page; $script:mine += $app }
# Starts Artery once more. What it does is for the window that is there already.
function Start-Again($page) { $p = if ($page) { Start-Process $Exe -ArgumentList $page -PassThru } else { Start-Process $Exe -PassThru }; $null = $p.Handle; $script:mine += $p; $p }
function Get-Tabs { try { @(([IO.File]::ReadAllText("$folder\tabs.json") | ConvertFrom-Json).tabs.url) } catch { @() } }
function Wait-Tabs($n) { for ($i = 0; $i -lt 50; $i++) { $t = @(Get-Tabs); if ($t.Count -eq $n) { break }; Start-Sleep -Milliseconds 100 }; , $t }
try {
  Start-Sleep -Milliseconds 700
  Start-Mine "$one/in"; Wait-Title 'a page signs in' 'I am nobody*' 12
  $null = [W]::EnableWindow($h, $true); $null = [W]::PostMessageW($h, 0x112, [IntPtr]0xF020, [IntPtr]0); Start-Sleep -Milliseconds 800; $was = [W]::Hidden($h)
  $sw = [Diagnostics.Stopwatch]::StartNew(); $p = Start-Again "$two/in"; $ended = $p.WaitForExit(5000)
  Check 'a second start ends' ($ended -and $p.ExitCode -eq 0) "$($sw.ElapsedMilliseconds) ms"
  $tabs = Wait-Tabs 2; Check 'and its address is a second tab of the first' ($tabs.Count -eq 2 -and $tabs[1] -eq "$two/in") ($tabs -join ' ')
  Check 'which is no longer minimised' ($was -and ![W]::Hidden($h)) "minimised before: $was"
  $app.Refresh(); Start-Sleep 1; [W]::Shot($h, "$Shots\one-profile.png")
  $p = Start-Again ''; $null = $p.WaitForExit(5000); Start-Sleep -Milliseconds 500; $app.Refresh()
  Check 'a start without an address gives an empty tab' ($p.HasExited -and $app.MainWindowTitle -eq 'Artery') "the title is '$($app.MainWindowTitle)'"
  Close-App; $script:tabs = Get-Tabs

  $env:ARTERY_SLOW_FILES = '300'; Start-Mine "$one/who"; $env:ARTERY_SLOW_FILES = $null
  Wait-Title 'after a restart the first login is there' 'I am user=tester - *' 12
  $p = Start-Again "$two/who"; $null = $p.WaitForExit(5000); $tabs = Wait-Tabs 4
  Wait-Title 'and the second one too' 'I am user=tester - *'; Check 'in tabs of their own' ($tabs[-1] -eq "$two/who") ($tabs -join ' ')
  $p = Start-Again "$two/late"; Wait-Title 'a page signs in after it has loaded' 'Signed in late*' 8
  Start-Sleep -Milliseconds 300; $sw.Restart(); Close-App; $took = $sw.ElapsedMilliseconds
  $left = (Get-ChildItem $folder -Force | ForEach-Object Name) -join ' '
  Check 'a window on a slow disk ends when all is written' ((Get-Tabs)[-1] -eq "$two/late" -and $left -notmatch 'blood-tmp') "$took ms; $left"
  Start-Mine "$two/who"; Wait-Title 'a login just before the end is there after a restart' 'I am user=tester; late=1 - *' 12

  $family = @(Get-Family).Id; Stop-Process -Id $app.Id -Force; $null = $app.WaitForExit(3000); $sw.Restart()
  Start-Mine "$two/who"; Check 'a killed window leaves the lock free' (!$app.HasExited -and $h -ne 0) "a window again after $($sw.ElapsedMilliseconds) ms"
  Wait-Title 'and the logins' 'I am user=tester; late=1 - *' 12
  $left = @(Find-Left $family | Where-Object { $_ }); Check 'and no engine behind' ($left.Count -eq 0) "left: $left"

  $null = [Stuck]::NtSuspendProcess($app.Handle); $before = (Get-FileHash "$folder\tabs.json").Hash
  $p = Start-Again "$one/two"; Start-Sleep 4; $p.Refresh()
  Check 'when the first one is stuck, the second says so' ([Stuck]::Says($p.MainWindowHandle) -like 'Artery is already running*') ([Stuck]::Says($p.MainWindowHandle))
  Check 'and writes nothing' ((Get-FileHash "$folder\tabs.json").Hash -eq $before) 'tabs.json'
  if (!$p.HasExited) { Stop-Process -Id $p.Id -Force }; $null = [Stuck]::NtResumeProcess($app.Handle)
  Start-Sleep 1; Close-App

  Remove-Item "$folder\tabs.json"; $both = @((Start-Again "$one/two"), (Start-Again "$one/files")); Start-Sleep 5
  $alive = @($both | Where-Object { !$_.HasExited }); $tabs = Wait-Tabs 2
  Check 'two starts at the same moment give one window with both' ($alive.Count -eq 1 -and $tabs.Count -eq 2) "$($alive.Count) windows, tabs $tabs"
} finally {
  $script:mine | Where-Object { !$_.HasExited } | ForEach-Object { Stop-Process -Id $_.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item $folder -Recurse -Force -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails

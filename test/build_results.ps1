# The engine's build script without an engine build: a stand-in for the compiler, and saved results in a folder of their own.
# usage: powershell -File test\build_results.ps1
$ErrorActionPreference = 'Stop'; $root = Split-Path $PSScriptRoot; . "$root\build-results.ps1"; $script:fails = 0
function Check($what, $ok, $why = '') { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what$(if (!$ok) { " ($why)" })" }
$dir = "$root\.work\trial"; Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory "$dir\src\pkg\net\tests", "$dir\src\pkg\app"
function Put($name, $text) { [IO.File]::WriteAllText("$dir\$name", $text) }
function Get-Text($name) { if (Test-Path "$dir\$name") { [IO.File]::ReadAllText("$dir\$name").Trim() } }

# What is compared.
Put 'src\pkg\net\a.blood' 'one'; Put 'src\pkg\net\a_tests.blood' 'one'; Put 'src\pkg\net\tests\b.blood' 'one'; Put 'src\pkg\app\c.blood' 'one'
$store = "$dir\db"; $null = New-Item -ItemType Directory $store; Put 'db\x' 'good'
Check 'without results it starts from nothing' (Get-FreshReason $store (Get-Sums "$dir\src"))
Save-Results $store (Get-Sums "$dir\src")
(Get-Item "$dir\src\pkg\net\a.blood").LastWriteTime = (Get-Date).AddDays(1)
Check 'a new date alone changes nothing' (!(Get-FreshReason $store (Get-Sums "$dir\src")))
Put 'src\pkg\net\a_tests.blood' 'two'; Put 'src\pkg\net\tests\b.blood' 'two'; Check 'nor do tests' (Test-SameSums $store (Get-Sums "$dir\src"))
Put 'src\pkg\app\c.blood' 'two'; Check 'a change at the top builds on' (!(Get-FreshReason $store (Get-Sums "$dir\src")) -and !(Test-SameSums $store (Get-Sums "$dir\src")))
Put 'src\pkg\net\a.blood' 'two'; $why = Get-FreshReason $store (Get-Sums "$dir\src"); Check 'one at the bottom does not' ($why -like '1 files*pkg/net/a.blood') $why
Remove-Item "$dir\src\pkg\net\a.blood"; $why = Get-FreshReason $store (Get-Sums "$dir\src"); Check 'nor does a file that is gone' ($why -like '1 files*') $why

# The whole script. The stand-in writes into the results as the compiler does, and ends as it is told.
Put 'tool.cmd' "@echo off`r`necho %*>> `"%~dp0said.txt`"`r`nif `"%1`"==`"check`" echo a mistake& exit /b %CHECK_CODE%`r`nif not exist `"%~dp0db`" mkdir `"%~dp0db`"`r`necho %STAMP%> `"%~dp0db\x`"`r`nif defined LAST `"%~dp0blood.exe`" -n %LAST% 127.0.0.1 >nul`r`nexit /b %BUILD_CODE%`r`n"
Copy-Item "$env:windir\System32\PING.EXE" "$dir\blood.exe" # something that can be paused
function Start-Trial($stamp, $check, $build, [string[]]$more = @()) {
  Remove-Item "$dir\said.txt" -ErrorAction SilentlyContinue; $env:STAMP = $stamp; $env:CHECK_CODE = $check; $env:BUILD_CODE = $build
  $script:out = (powershell -NoProfile -ExecutionPolicy Bypass -File "$root\build-engine.ps1" -Db ../.work/trial/db -Tool "$dir\tool.cmd" @more) -join "`n"; $script:code = $LASTEXITCODE; $script:said = "$(Get-Text 'said.txt')"
}
Start-Trial 'bad' 1 0 '-Fresh'; Check 'a mistake in the check ends it before the build' ($code -eq 1 -and $said -notlike '*build*' -and $out -like '*a mistake*' -and (Get-Text 'db\x') -eq 'good') "$code $said"
Start-Trial 'bad' 0 1 '-Fresh'; Check 'a failed build from nothing leaves the last good results' ($code -eq 1 -and $said -like '*check*build*' -and (Get-Text 'db\x') -eq 'good' -and (Get-Text 'db-good\x') -eq 'good') "$code $said"
Put 'db-busy' ''; Put 'db\x' 'half'; Start-Results $store $false; Check 'so does one that was cut off' ((Get-Text 'db\x') -eq 'good'); Remove-Item "$dir\db-busy"
Start-Trial 'new' 0 0 '-Fresh'; Check 'a good one replaces them' ($code -eq 0 -and (Get-Text 'db\x') -eq 'new' -and (Get-Text 'db-good\x') -eq 'new') "$code $(Get-Text 'db-good\x')"
Start-Trial 'next' 0 1; Check 'the next one goes on from them without a check, and harms nothing when it fails' ($said -notlike '*check*' -and (Get-Text 'db\x') -eq 'new' -and !(Test-Path "$dir\db-busy")) $said
# With these limits it is paused again and again. The file that lets a build go on ends that.
$null = Start-Job { Start-Sleep 8; for ($i = 0; $i -lt 60; $i++) { $null = New-Item "$using:root\.work\build-continue" -Force; Start-Sleep -Milliseconds 200 } }
$env:LAST = '2'; Start-Trial 'slow' 0 0 '-PauseRamMB', '90000', '-ResumeRamMB', '95000', '-TellSec', '2'; Remove-Item Env:LAST
$line = ($out -split "`n" | Where-Object { $_ -like '*memory in use*' }) -join ' '; Check 'a pause that lasts names what uses the memory' ($line -match 'in use: .+ \d+ MB, .+ \d+ MB') $out; "INFO $line"
Get-Job | Remove-Job -Force; Remove-Item "$root\.work\build-continue" -ErrorAction SilentlyContinue; Remove-Item $dir -Recurse -Force; "$script:fails failed"; exit $script:fails

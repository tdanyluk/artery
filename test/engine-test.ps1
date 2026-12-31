# Runs tests of one engine package, with the memory guard of the engine build: compiling engine/web takes 20 GB.
# usage: engine-test.ps1 engine/web "a word of the test's name" [-Engine C:\...\engine]
param([Parameter(Mandatory)][string]$Package, [string]$Word = '', [string]$Engine = "$PSScriptRoot\..\engine")
$root = Resolve-Path "$PSScriptRoot\.."; $out = "$root\.work\test-$($Package -replace '\W', '-').txt"
$only = if ($Word) { " -k `"$Word`"" } else { '' }
$run = Start-Process cmd -ArgumentList "/c `"$root\.tools\env.cmd 21f blood test pkg/$Package$only > `"$out`" 2>&1`"" -WorkingDirectory (Resolve-Path $Engine) -WindowStyle Hidden -PassThru
$null = $run.Handle
powershell -NoProfile -ExecutionPolicy Bypass -File "$root\build-engine.ps1" -Attach $run.Id -Every 60 | Select-Object -Last 2
Get-Content $out | Where-Object { $_ -match '^ok|fail|rejected|refused|listed=' } | Select-Object -First 20
exit $run.ExitCode

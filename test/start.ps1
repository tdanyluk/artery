# usage: start.ps1 [-Exe window]. Tests the empty page, the icon's menu, and Copy and Paste in the address bar's menu, in the real window.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe")
. "$PSScriptRoot\win.ps1"
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-start.json"
$marks = @(@('https://en.wikipedia.org/', 'Wikipedia'), @('https://telex.hu/', 'Telex'), @('https://www.youtube.com/', 'YouTube'), @('https://github.com/', 'GitHub'),
  @('https://www.bbc.com/news', 'BBC News'), @('https://news.ycombinator.com/', 'Hacker News'), @('https://www.reddit.com/', 'https://www.reddit.com/')) | ForEach-Object { @{ url = $_[0]; title = $_[1] } }
@{ home = 'https://www.bbc.com/news'; bookmarks = $marks } | ConvertTo-Json -Depth 4 | ForEach-Object { [IO.File]::WriteAllText($env:ARTERY_SETTINGS, $_) }
# Right-clicks the address bar and takes the line of its menu at height `y`: Cut 97, Copy 127, Paste 157, Select all 187.
function Use-Box($y) { [W]::RightClick($h, 500, 62); Start-Sleep -Milliseconds 400; [W]::Click($h, 220, $y); Start-Sleep -Milliseconds 300 }
try {
  Start-App
  Start-Sleep 5
  [W]::Click($h, 235, 22); Start-Sleep 1
  [W]::Shot($h, "$PSScriptRoot\shots\start.png")
  [W]::RightClick($h, 133, 62); Start-Sleep -Milliseconds 700
  [W]::Shot($h, "$PSScriptRoot\shots\start-menu.png")
  [W]::Key($h, 0x1B); Start-Sleep -Milliseconds 400
  # The clipboard is yours: only a text is replaced for a moment, and it comes back.
  Add-Type -AssemblyName System.Windows.Forms
  $before = try { [Windows.Forms.Clipboard]::GetText() } catch { '' }
  $empty = try { @([Windows.Forms.Clipboard]::GetDataObject().GetFormats()).Count -eq 0 } catch { $false }
  if ($before -or $empty) {
    try {
      [Windows.Forms.Clipboard]::SetText('localhost:9/pasted')
      [W]::Click($h, 500, 62); Start-Sleep -Milliseconds 600
      Use-Box 157; Start-Sleep -Milliseconds 700
      [W]::Shot($h, "$PSScriptRoot\shots\start-paste.png")
      [Windows.Forms.Clipboard]::SetText('other')
      [W]::Click($h, 700, 400); Start-Sleep -Milliseconds 400
      [W]::Click($h, 500, 62); Start-Sleep -Milliseconds 600
      Use-Box 187; Use-Box 127; Start-Sleep -Milliseconds 700
      $got = [Windows.Forms.Clipboard]::GetText()
      if ($got -ne 'other') { "PASS Copy in the menu of the address bar took the address ($($got.Length) letters)" } else { 'FAIL Copy in the menu of the address bar took nothing' }
    } finally { if ($before) { [Windows.Forms.Clipboard]::SetText($before) } else { [Windows.Forms.Clipboard]::Clear() } }
  } else { 'skipped: Copy and Paste, as the clipboard holds something that is not text' }
} finally { if (!$app.HasExited) { Stop-Process -Id $app.Id -Force } }

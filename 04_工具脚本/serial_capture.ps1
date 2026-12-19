param(
  [string]$Port = 'COM10',
  [int]$Seconds = 150,
  [string]$Out = "$env:TEMP\phm_serial.txt"
)
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$sb = New-Object System.Text.StringBuilder
$sp = $null
$enc = New-Object System.Text.UTF8Encoding $false
$lastFlush = 0
$reopen = 0
while ($sw.ElapsedMilliseconds -lt $Seconds * 1000) {
  if ($sp -eq $null) {
    try {
      $sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
      $sp.ReadTimeout = 100
      $sp.DtrEnable = $true
      $sp.RtsEnable = $true
      $sp.Open()
    } catch { $sp = $null; Start-Sleep -Milliseconds 150; continue }
  }
  try {
    $chunk = $sp.ReadExisting()
    if ($chunk.Length -gt 0) { [void]$sb.Append($chunk) }
  } catch {
    try { $sp.Close() } catch {}
    $sp = $null
    $reopen++
    Start-Sleep -Milliseconds 300
  }
  if ($sb.Length -gt 0 -and ($sw.ElapsedMilliseconds - $lastFlush) -gt 1000) {
    [System.IO.File]::WriteAllText($Out, $sb.ToString(), $enc)
    $lastFlush = $sw.ElapsedMilliseconds
  }
  Start-Sleep -Milliseconds 25
}
if ($sp -ne $null) { try { $sp.Close() } catch {} }
[System.IO.File]::WriteAllText($Out, $sb.ToString(), $enc)
Write-Output ("captured={0} chars reopen={1} -> {2}" -f $sb.Length, $reopen, $Out)

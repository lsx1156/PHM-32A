param(
    [string]$Port = 'COM10',
    [string]$Out  = 'D:\phm_soak.log',
    [int]$Hours   = 24
)

$dir = Split-Path -Parent $Out
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }

$deadline = (Get-Date).AddHours($Hours)
$sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
$sp.ReadTimeout = 500

$script:pending = ''
while ((Get-Date) -lt $deadline) {
    try {
        if (-not $sp.IsOpen) {
            $sp.Open()
            $sp.DtrEnable = $true
            $sp.RtsEnable = $true
        }
        $chunk = $sp.ReadExisting()
        if ($chunk -and $chunk.Length -gt 0) {
            # 串口按块到达，一次 ReadExisting 可能停在半行。必须把残行留到下一块，
            # 否则 [hb] 会被拦腰截断、正则永远匹配不上（issue #1 m5）。
            $script:pending += $chunk
            $parts = $script:pending -split "`r?`n"
            $script:pending = $parts[-1]
            $done = if ($parts.Length -gt 1) { $parts[0..($parts.Length - 2)] } else { @() }
            $ts = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss.fff')
            foreach ($line in $done) {
                if ($line.Trim().Length -gt 0) {
                    "$ts,$line" | Add-Content -Path $Out -Encoding utf8
                }
            }
            if ($done.Length -eq 0) { Start-Sleep -Milliseconds 50 }
        } else {
            Start-Sleep -Milliseconds 200
        }
    } catch {
        try { $sp.Close() } catch {}
        Start-Sleep -Seconds 2
    }
}
if ($script:pending -and $script:pending.Trim().Length -gt 0) {
    $ts = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss.fff')
    "$ts,$script:pending" | Add-Content -Path $Out -Encoding utf8
}
try { $sp.Close() } catch {}

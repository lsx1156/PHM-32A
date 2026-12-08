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

while ((Get-Date) -lt $deadline) {
    try {
        if (-not $sp.IsOpen) {
            $sp.Open()
            $sp.DtrEnable = $true
            $sp.RtsEnable = $true
        }
        $chunk = $sp.ReadExisting()
        if ($chunk -and $chunk.Length -gt 0) {
            $ts = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss.fff')
            foreach ($line in ($chunk -split "`r?`n")) {
                if ($line.Trim().Length -gt 0) {
                    "$ts,$line" | Add-Content -Path $Out -Encoding utf8
                }
            }
        } else {
            Start-Sleep -Milliseconds 200
        }
    } catch {
        try { $sp.Close() } catch {}
        Start-Sleep -Seconds 2
    }
}
try { $sp.Close() } catch {}

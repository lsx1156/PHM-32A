param(
    [int]$Seconds = 15,
    [int]$Baud = 115200
)

# PHM-32A: read the RP2350 USB CDC console.
# Zephyr CDC-ACM only delivers bytes once DTR/RTS are asserted, so probe each
# port for real traffic instead of trusting the port name.
function Open-Probe([string]$name, [int]$baud) {
    try {
        $p = New-Object System.IO.Ports.SerialPort $name, $baud, 'None', 8, 'One'
        $p.DtrEnable = $true
        $p.RtsEnable = $true
        $p.ReadTimeout = 300
        $p.Open()
        Start-Sleep -Milliseconds 1200
        $probe = $p.ReadExisting()
        if ($probe.Length -gt 0) { return @{ port = $p; text = $probe } }
        $p.Close()
    } catch {
    }
    return $null
}

$found = $null
$deadline = (Get-Date).AddSeconds(45)
while ((Get-Date) -lt $deadline -and -not $found) {
    foreach ($name in [System.IO.Ports.SerialPort]::GetPortNames()) {
        $r = Open-Probe $name $Baud
        if ($r) { $found = $r; Write-Host "== port $name =="; break }
    }
    if (-not $found) { Start-Sleep -Milliseconds 500 }
}

if (-not $found) {
    Write-Host "no CDC port produced output"
    exit 1
}

$port = $found.port
Write-Host -NoNewline $found.text
$buf = New-Object System.Text.StringBuilder
[void]$buf.Append($found.text)

$stop = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $stop) {
    try {
        $chunk = $port.ReadExisting()
        if ($chunk.Length -gt 0) {
            [void]$buf.Append($chunk)
            Write-Host -NoNewline $chunk
        }
    } catch {
        Break
    }
    Start-Sleep -Milliseconds 200
}

try { $port.Close() } catch {}
Write-Host ""
Write-Host "== captured $($buf.Length) chars =="

# bench_ab.ps1 -- flash AB image, capture two bench lines, delegate report to python
# IMPORTANT: keep this file ASCII-only (PowerShell 5.1 reads non-ASCII as ANSI and fails).
param(
    [int]$Hours = 9,
    [string]$Uf2 = '<REPO>\03_固件\target\nested\phm_bench_ab.uf2'
)
$ErrorActionPreference = 'Continue'
$py = '<USER>\AppData\Local\Programs\Python\Python312\python.exe'
$root = '<REPO>'

Write-Output "waiting for RP2350 BOOTSEL volume (max $Hours h) ..."
$deadline = (Get-Date).AddHours($Hours)
$ok = $false
while ((Get-Date) -lt $deadline) {
    if (Test-Path 'G:\INFO_UF2.TXT') {
        $txt = Get-Content 'G:\INFO_UF2.TXT' -Raw -ErrorAction SilentlyContinue
        if ($txt -match 'RP2350') { $ok = $true; break }
    }
    Start-Sleep -Milliseconds 500
}
if (-not $ok) { Write-Output 'TIMEOUT: no BOOTSEL'; exit 4 }

Write-Output 'BOOTSEL found, flashing ...'
& $py (Join-Path $root '04_工具脚本\flash_target.py') $Uf2
$rc = $LASTEXITCODE
Write-Output "flash exit=$rc"
if ($rc -ne 0) { exit 5 }

Start-Sleep -Seconds 6
$port = $null
for ($i = 0; $i -lt 100; $i++) {
    $names = [System.IO.Ports.SerialPort]::GetPortNames()
    if ($names.Count -gt 0) { $port = $names[0]; break }
    Start-Sleep -Milliseconds 100
}
Write-Output "port=$port"
$buf = ''
if ($port) {
    $sp = New-Object System.IO.Ports.SerialPort $port, 115200, 'None', 8, 'One'
    $sp.DtrEnable = $true; $sp.RtsEnable = $true
    try {
        $sp.Open()
        for ($k = 0; $k -lt 120; $k++) {
            try { $buf += $sp.ReadExisting() } catch {}
            Start-Sleep -Milliseconds 80
            if ($buf -match 'bench2') { break }
        }
        $sp.Close()
    } catch { Write-Output ("serial: " + $_.Exception.Message) }
}
$b1 = ($buf -split "`n" | Where-Object { $_ -match '\[bench\] reps' } | Select-Object -First 1)
$b2 = ($buf -split "`n" | Where-Object { $_ -match '\[bench2\] reps' } | Select-Object -First 1)
Write-Output "orig: $b1"
Write-Output "opt : $b2"

& $py (Join-Path $root '04_工具脚本\bench_result.py') $b1 $b2
Write-Output "report exit=$LASTEXITCODE"

# bench_ab.ps1 -- flash AB image, capture two bench lines, delegate report to python.
# Keep this file ASCII-only: PowerShell 5.1 reads -File content as ANSI.
param(
    [int]$Hours = 9
)
$ErrorActionPreference = 'Continue'

# Resolve paths without embedding non-ASCII literals:
$scriptDir = $PSScriptRoot                                  # ...\04_xxxx
$root = Split-Path -Parent $scriptDir                      # ...\END
$dir03 = (Get-ChildItem -Path $root -Directory | Where-Object { $_.Name -like '03_*' } | Select-Object -First 1).FullName
$uf2 = Join-Path $dir03 'target\nested\phm_bench_ab.uf2'
$flash = Join-Path $scriptDir 'flash_target.py'
$report = Join-Path $scriptDir 'bench_result.py'
$pyCmd = Get-Command python -ErrorAction SilentlyContinue
$py = if ($pyCmd) { $pyCmd.Source } else { Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe' }
if (-not (Test-Path $py)) { Write-Output 'python not found: add python to PATH or install Python 3.12'; exit 1 }
Write-Output "uf2=$uf2"
Write-Output "py=$py"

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
& $py $flash $uf2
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

& $py $report $b1 $b2
Write-Output "report exit=$LASTEXITCODE"

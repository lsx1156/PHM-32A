# 盲二分驱动 v2：每次用唯一文件名，避免同名覆盖导致只写入前半段。
# 判据：串口出现 "core1 launched entry=0x10100049" 说明新核 1 镜像真的进了 flash
#       （c1_sched 那版是 0x10100195，看到它就说明第二段没写进去）。
$ErrorActionPreference = 'Continue'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$base = ($repo + '\03_固件\target\nested')
$log  = ($repo + '\05_记录\实验数据\bisect_log2.txt')
New-Item -ItemType Directory -Force -Path (Split-Path $log) | Out-Null

$variants = @(
    @{ Name = 'm4f_timers_off'; Uf2 = "$base\phm_nested_m4f_timers_off.uf2"; Expect = '0x10100049' },
    @{ Name = 'm4g_heap12k';    Uf2 = "$base\phm_nested_m4g_heap12k.uf2";    Expect = '0x10100049' },
    @{ Name = 'm4h_nopreempt';  Uf2 = "$base\phm_nested_m4h_nopreempt.uf2";  Expect = '0x10100049' }
)

function Read-Console([int]$seconds) {
    $deadline = (Get-Date).AddSeconds($seconds)
    $acc = ''
    while ((Get-Date) -lt $deadline) {
        try {
            $p = New-Object System.IO.Ports.SerialPort 'COM10', 115200, 'None', 8, 'One'
            $p.ReadTimeout = 500; $p.DtrEnable = $true; $p.RtsEnable = $true
            $p.Open(); Start-Sleep -Milliseconds 600
            $acc += $p.ReadExisting(); $p.Close()
        } catch { Start-Sleep -Milliseconds 400 }
    }
    return $acc
}

foreach ($v in $variants) {
    Write-Output "=== waiting BOOTSEL for $($v.Name) ==="
    $deadline = (Get-Date).AddSeconds(1200)
    while ((Get-Date) -lt $deadline -and -not (Test-Path 'G:\INFO_UF2.TXT')) { Start-Sleep -Milliseconds 600 }
    if (-not (Test-Path 'G:\INFO_UF2.TXT')) { Write-Output "TIMEOUT $($v.Name)"; continue }

    $landed = $false
    for ($try = 1; $try -le 3 -and -not $landed; $try++) {
        Get-ChildItem 'G:\*.uf2' -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        $name = "v{0}.uf2" -f $try
        try { Copy-Item $v.Uf2 ("G:\" + $name) -Force -ErrorAction Stop } catch { Start-Sleep -Milliseconds 800; continue }
        for ($i = 0; $i -lt 16; $i++) {
            if (-not (Test-Path 'G:\INFO_UF2.TXT')) { $landed = $true; break }
            Start-Sleep -Milliseconds 500
        }
        if (-not $landed) { Write-Output "attempt $try did not take, retrying with a new name" }
    }
    if (-not $landed) { Write-Output "FLASH FAILED $($v.Name)"; Add-Content $log "`n===== $($v.Name): flash not accepted ====="; continue }

    Write-Output "flashed $($v.Name), reading"
    Start-Sleep -Seconds 4
    $text = Read-Console 7
    $entryOk = $text -match [regex]::Escape("entry=$($v.Expect)")
    Write-Output "--- $($v.Name): new image landed = $entryOk ---"
    Write-Output $text
    Add-Content $log "`n===== $($v.Name) landed=$entryOk ====="
    Add-Content $log $text
}

Write-Output 'bisect v2 finished'

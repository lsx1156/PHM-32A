# 盲二分驱动：每个变体等一次 BOOTSEL，烧写、抓串口、落盘日志。
# 用法：powershell -File bisect.ps1
$ErrorActionPreference = 'Continue'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$base = ($repo + '\03_固件\target\nested')
$log  = ($repo + '\05_记录\实验数据\bisect_log.txt')
New-Item -ItemType Directory -Force -Path (Split-Path $log) | Out-Null

$variants = @(
    @{ Name = 'm4f_timers_off'; Uf2 = "$base\phm_nested_m4f_timers_off.uf2" },
    @{ Name = 'm4g_heap12k';    Uf2 = "$base\phm_nested_m4g_heap12k.uf2" },
    @{ Name = 'm4h_nopreempt';  Uf2 = "$base\phm_nested_m4h_nopreempt.uf2" }
)

function Read-Console([int]$seconds) {
    $deadline = (Get-Date).AddSeconds($seconds)
    $acc = ''
    while ((Get-Date) -lt $deadline) {
        try {
            $p = New-Object System.IO.Ports.SerialPort 'COM10', 115200, 'None', 8, 'One'
            $p.ReadTimeout = 500; $p.DtrEnable = $true; $p.RtsEnable = $true
            $p.Open(); Start-Sleep -Milliseconds 700
            $acc += $p.ReadExisting(); $p.Close()
        } catch { Start-Sleep -Milliseconds 400 }
    }
    return $acc
}

foreach ($v in $variants) {
    Write-Output "=== waiting BOOTSEL for $($v.Name) ==="
    $deadline = (Get-Date).AddSeconds(1200)
    while ((Get-Date) -lt $deadline -and -not (Test-Path 'G:\INFO_UF2.TXT')) {
        Start-Sleep -Milliseconds 700
    }
    if (-not (Test-Path 'G:\INFO_UF2.TXT')) {
        Write-Output "TIMEOUT $($v.Name)"
        Add-Content $log "`n===== $($v.Name): TIMEOUT waiting for BOOTSEL ====="
        continue
    }

    for ($try = 1; $try -le 3; $try++) {
        try { Copy-Item $v.Uf2 'G:\' -Force -ErrorAction Stop; break }
        catch { Start-Sleep -Milliseconds 700 }
    }
    Write-Output "copied $($v.Name)"

    # 观察卷是否消失；不消失说明镜像没被接受，再来一次
    $gone = $false
    for ($i = 0; $i -lt 24; $i++) {
        if (-not (Test-Path 'G:\INFO_UF2.TXT')) { $gone = $true; break }
        Start-Sleep -Milliseconds 500
    }
    if (-not $gone) {
        Write-Output "volume still present, copying again"
        Start-Sleep -Milliseconds 800
        try { Copy-Item $v.Uf2 'G:\' -Force -ErrorAction Stop } catch { }
        for ($i = 0; $i -lt 24; $i++) {
            if (-not (Test-Path 'G:\INFO_UF2.TXT')) { break }
            Start-Sleep -Milliseconds 500
        }
    }

    Start-Sleep -Seconds 4
    $text = Read-Console 6
    Write-Output "--- $($v.Name) console ---"
    Write-Output $text
    Add-Content $log "`n===== $($v.Name) ====="
    Add-Content $log $text
}

Write-Output 'bisect finished'

# bench_ab.ps1 -- flash phm_bench_ab.uf2 and capture [bench]/[bench2] lines (ASCII only)
param(
    [int]$Hours = 10,
    [string]$Uf2 = '<REPO>\03_固件\target\nested\phm_bench_ab.uf2'
)
$ErrorActionPreference = 'Continue'
$py = '<USER>\AppData\Local\Programs\Python\Python312\python.exe'
$root = '<REPO>'
$out = Join-Path $root '05_记录\实验数据\bench_AB_result.md'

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
Write-Output "flash exit=$LASTEXITCODE"
if ($LASTEXITCODE -ne 0) { exit 5 }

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
            if ($buf -match '\[bench2\]') { break }
        }
        $sp.Close()
    } catch { Write-Output "serial: $($_.Exception.Message)" }
}
$b1 = ($buf -split "`n" | Where-Object { $_ -match '\[bench\] reps' } | Select-Object -First 1)
$b2 = ($buf -split "`n" | Where-Object { $_ -match '\[bench2\] reps' } | Select-Object -First 1)
Write-Output "orig: $b1"
Write-Output "opt : $b2"

$md = @()
$md += '# BENCH-1 原始版 / 优化版 同镜像对比'
$md += ''
$md += ('- 采集时间：' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
$md += '- 固件：`phm_bench_ab.uf2`（同一次启动内先后执行两版，避免跨次测量误差）'
$md += ''
$md += '| 版本 | 串口原始行 |'
$md += '|---|---|'
$md += ('| 原始（volatile + 函数调用） | `' + $b1 + '` |')
$md += ('| 优化（局部变量 + 内联） | `' + $b2 + '` |')
$md += ''
$md += '说明：两版对同一组状态计算出相同 `chk` 时，才说明"等价负载"，否则作废重测。'
$md | Set-Content $out -Encoding UTF8
Write-Output "written $out"

Push-Location $root
git add -A 2>&1 | Out-Null
git -c user.name='PHM-32A' -c user.email='dev@phm32a.local' commit -q -m "test(bench): BENCH-1 原始版与优化版同镜像实测对比"
git log --oneline -1
Pop-Location

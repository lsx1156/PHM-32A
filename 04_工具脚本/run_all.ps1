# 一键：重建文档 -> 跑仿真 -> 在板回归
# 用法： powershell -ExecutionPolicy Bypass -File 04_工具脚本\run_all.ps1 -Seconds 45
param(
    [int]$Seconds = 45,
    [string]$Port = 'COM10',
    [string]$Tag = '回归',
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$pyCmd = Get-Command python -ErrorAction SilentlyContinue
$py = if ($pyCmd) { $pyCmd.Source } else { Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe' }
if (-not (Test-Path $py)) { throw 'python not found: add python to PATH or install Python 3.12' }

Write-Host '== 1/3 重建文档与图纸 ==' -ForegroundColor Cyan
if (-not $SkipBuild) {
    & $py (Join-Path $PSScriptRoot 'build_all.py')
} else {
    Write-Host '   跳过'
}

Write-Host '== 2/3 算法仿真 ==' -ForegroundColor Cyan
& $py (Join-Path $root '06_交付\仿真\sim_plc.py')

Write-Host '== 3/3 在板回归 ==' -ForegroundColor Cyan
& $py (Join-Path $PSScriptRoot 'verify\run_verify.py') --port $Port --seconds $Seconds --tag $Tag
$code = $LASTEXITCODE

Write-Host ''
Write-Host "完成。回归退出码 $code（0=全通过）。报告在 05_记录\验证\" -ForegroundColor Green
exit $code

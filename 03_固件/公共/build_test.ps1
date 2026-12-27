# 公共层构建与测试（PC 侧，clang）
# 用法：powershell -ExecutionPolicy Bypass -File build_test.ps1
# 只编译 03_固件\公共 下的内核无关代码，不依赖 pico-sdk 与任何硬件。

$ErrorActionPreference = 'Stop'
$OutputEncoding = [System.Text.Encoding]::UTF8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$root   = Split-Path -Parent $MyInvocation.MyCommand.Path
$inc    = Join-Path $root 'include'
$srcDir = Join-Path $root 'src'
$testDir = Join-Path $root 'test'

$clang = 'C:\Program Files\LLVM\bin\clang.exe'
if (-not (Test-Path $clang)) {
    throw "clang not found: $clang"
}

$sources = Get-ChildItem -Path $srcDir -Filter *.c | Select-Object -ExpandProperty FullName

function Build-And-Run {
    param([string]$Name, [string]$TestFile)
    $out = Join-Path $testDir ("{0}.exe" -f $Name)
    $all = @($sources) + @((Join-Path $testDir $TestFile))
    $args = @('-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I', $inc, '-o', $out) + $all
    Write-Host ("=== {0} ===" -f $Name)
    & $clang @args
    if ($LASTEXITCODE -ne 0) {
        throw "build failed for $Name, exit code $LASTEXITCODE"
    }
    & $out | Out-Host
    $code = $LASTEXITCODE
    Write-Host ""
    return $code
}

$r1 = Build-And-Run -Name 'phm_test' -TestFile 'test_main.c'
$r2 = Build-And-Run -Name 'phm_test_app' -TestFile 'test_app.c'
$r3 = Build-And-Run -Name 'phm_test_prog' -TestFile 'test_prog.c'

if (($r1 -ne 0) -or ($r2 -ne 0) -or ($r3 -ne 0)) {
    Write-Host ("FAILED: unit={0} integration={1} prog={2}" -f $r1, $r2, $r3)
    exit 1
}
Write-Host "ALL TESTS PASSED"
exit 0


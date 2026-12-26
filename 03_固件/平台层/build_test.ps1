# 平台层（runner）PC 侧集成测试（clang）
# 用法：powershell -ExecutionPolicy Bypass -File build_test.ps1
$ErrorActionPreference = 'Stop'
$OutputEncoding = [System.Text.Encoding]::UTF8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$here   = Split-Path -Parent $MyInvocation.MyCommand.Path
$fwRoot = Split-Path -Parent $here
$common = Join-Path $fwRoot '公共'
$inc1   = Join-Path $common 'include'
$inc2   = Join-Path $here 'include'
$src1   = Join-Path $common 'src'
$src2   = Join-Path $here 'src'
$test   = Join-Path $here 'test\test_runner.c'
$clang  = 'C:\Program Files\LLVM\bin\clang.exe'

if (-not (Test-Path $clang)) { throw "clang not found: $clang" }

$all = @()
$all += Get-ChildItem $src1 -Filter *.c | Select-Object -ExpandProperty FullName
$all += Get-ChildItem $src2 -Filter *.c | Select-Object -ExpandProperty FullName
$all += @($test)

$out = Join-Path $here 'test\phm_test_runner.exe'
& $clang -std=c11 -O2 -Wall -Wextra -Werror -I $inc1 -I $inc2 -o $out @all
if ($LASTEXITCODE -ne 0) { throw "build failed, exit $LASTEXITCODE" }

& $out
$code = $LASTEXITCODE
if ($code -ne 0) {
    Write-Host "RUNNER TEST FAILED code=$code"
    exit 1
}
Write-Host "RUNNER TEST PASSED"
exit 0

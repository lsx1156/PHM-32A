$ErrorActionPreference = 'Stop'
$tc = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin'
$gcc = Join-Path $tc 'arm-none-eabi-gcc.exe'
$objcopy = Join-Path $tc 'arm-none-eabi-objcopy.exe'
$size = Join-Path $tc 'arm-none-eabi-size.exe'
$nm = Join-Path $tc 'arm-none-eabi-nm.exe'
$objdump = Join-Path $tc 'arm-none-eabi-objdump.exe'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$shim = Join-Path $here '..\shared'
$out = Join-Path $here 'c1_sched.elf'
$bin = Join-Path $here 'c1_sched.bin'

& $gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -O2 -g -std=gnu11 `
    -ffreestanding -fno-common -nostdlib -nostartfiles `
    "-I$shim" -T (Join-Path $here 'c1_sched.ld') `
    (Join-Path $here 'main.c') -o $out
if ($LASTEXITCODE -ne 0) { throw 'link failed' }

& $objcopy -O binary $out $bin
& $size $out
Write-Output '--- vector table (first 64 bytes) ---'
& $objdump -s -j .vectors $out | Select-Object -First 6
Write-Output '--- sizes ---'
Write-Output ("bin bytes = {0}" -f (Get-Item $bin).Length)

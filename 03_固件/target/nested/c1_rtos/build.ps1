# Build the core-1 FreeRTOS image with the plain arm-none-eabi toolchain.
# No Pico SDK here on purpose: this image is a bare payload that core 0
# starts via the SIO FIFO handshake, so it must not pull in SDK startup.
$ErrorActionPreference = 'Stop'

$tc   = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin'
$gcc  = Join-Path $tc 'arm-none-eabi-gcc.exe'
$objcopy = Join-Path $tc 'arm-none-eabi-objcopy.exe'
$size = Join-Path $tc 'arm-none-eabi-size.exe'

$kern = 'D:\pico-sdk\lib\FreeRTOS-Kernel'
$port = Join-Path $kern 'portable\GCC\ARM_CM33_NTZ\non_secure'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$sh   = Join-Path $here '..\shared'

$src = @(
    (Join-Path $here 'main.c'),
    (Join-Path $kern 'tasks.c'),
    (Join-Path $kern 'queue.c'),
    (Join-Path $kern 'list.c'),
    (Join-Path $kern 'timers.c'),
    (Join-Path $kern 'stream_buffer.c'),
    (Join-Path $kern 'portable\MemMang\heap_4.c'),
    (Join-Path $port 'port.c'),
    (Join-Path $port 'portasm.c')
)

# Note: "-I$var" must be a single interpolated string. Writing '-I' + $var
# inside @() makes PowerShell collapse the whole array into one element.
$inc = @(
    "-I$here",
    "-I$sh",
    "-I$kern\include",
    "-I$port"
)

$cflags = @(
    '-mcpu=cortex-m33', '-mthumb', '-mfloat-abi=soft',
    '-O2', '-std=gnu11',
    '-ffreestanding', '-fno-common', '-fno-strict-aliasing',
    '-Wall', '-Wextra', '-Wno-unused-parameter',
    '-D__ZEPHYR__=0'
)

$elf = Join-Path $here 'c1_rtos.elf'
$bin = Join-Path $here 'c1_rtos.bin'
$map = Join-Path $here 'c1_rtos.map'

$ldflags = @(
    '-T', (Join-Path $here 'c1_rtos.ld'),
    ('-Wl,-Map=' + $map),
    '-nostartfiles',
    '--specs=nosys.specs',
    '--specs=nano.specs',
    '-o', $elf
)
$prevPref = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
& $gcc @cflags @inc @src @ldflags 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -match 'error|Error' }
$rc = $LASTEXITCODE
$ErrorActionPreference = $prevPref
if ($rc -ne 0) { throw "link failed ($rc)" }

& $objcopy -O binary $elf $bin
& $size $elf
'{0} bytes -> {1}' -f (Get-Item $bin).Length, $bin

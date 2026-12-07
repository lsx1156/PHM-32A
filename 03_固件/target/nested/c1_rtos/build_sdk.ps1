# Build the core-1 image with the RP2350 FreeRTOS port (the same one the
# working standalone firmware uses) plus three SDK shims, so no SDK startup
# runs on the second core.
$ErrorActionPreference = 'Stop'

$tc  = 'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin'
$gcc = Join-Path $tc 'arm-none-eabi-gcc.exe'
$objcopy = Join-Path $tc 'arm-none-eabi-objcopy.exe'
$size = Join-Path $tc 'arm-none-eabi-size.exe'

$kern = 'D:\pico-sdk\lib\FreeRTOS-Kernel'
$port = Join-Path $kern 'portable\ThirdParty\GCC\RP2350_ARM_NTZ\non_secure'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$sh   = Join-Path $here '..\shared'
$shim = Join-Path $here 'sdk_shim'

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

# sdk_shim first: it must win over any real SDK header on the include path.
$inc = @(
    "-I$shim",
    "-I$here",
    "-I$sh",
    "-I$kern\include",
    "-I$port"
)

$cflags = @(
    '-mcpu=cortex-m33', '-mthumb', '-mfloat-abi=soft',
    '-O2', '-g', '-std=gnu11',
    '-ffreestanding', '-fno-common', '-fno-strict-aliasing',
    '-Wall', '-Wextra', '-Wno-unused-parameter',
    '-DLIB_PICO_MULTICORE=0',
    '-DconfigSUPPORT_PICO_SYNC_INTEROP=0',
    '-DconfigSUPPORT_PICO_TIME_INTEROP=0'
)

$elf = Join-Path $here 'c1_rtos_rp2350.elf'
$bin = Join-Path $here 'c1_rtos_rp2350.bin'
$map = Join-Path $here 'c1_rtos_rp2350.map'

$ldflags = @(
    '-T', (Join-Path $here 'c1_rtos.ld'),
    ('-Wl,-Map=' + $map),
    '-nostartfiles',
    '--specs=nosys.specs',
    '--specs=nano.specs',
    '-o', $elf
)

& $gcc @cflags @inc @src @ldflags
if ($LASTEXITCODE -ne 0) { throw "link failed" }

& $objcopy -O binary $elf $bin
& $size $elf
'{0} bytes -> {1}' -f (Get-Item $bin).Length, $bin

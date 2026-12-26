param(
    [Parameter(Mandatory=$true)][string]$Uf2,
    [Parameter(Mandatory=$true)][string]$Reader,
    [int]$WaitSeconds = 240,
    [int]$ReadSeconds = 20
)

# Wait for the RP2350 BOOTSEL volume, flash the UF2, then read the console.
# All paths arrive as parameters so this file stays pure ASCII.
$deadline = (Get-Date).AddSeconds($WaitSeconds)
$vol = $null
while ((Get-Date) -lt $deadline) {
    foreach ($d in (Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Name -match '^[A-Z]$' })) {
        if (Test-Path ("{0}:\INFO_UF2.TXT" -f $d.Name)) { $vol = "$($d.Name):"; break }
    }
    if ($vol) { break }
    Start-Sleep -Milliseconds 700
}

if (-not $vol) { Write-Host "TIMEOUT: BOOTSEL volume not found"; exit 2 }

Write-Host "BOOTSEL volume: $vol"
$info = (Get-Content ("{0}\INFO_UF2.TXT" -f $vol) -ErrorAction SilentlyContinue) -join ' | '
Write-Host $info
if ($info -notmatch 'RP2350') {
    Write-Host "WRONG BOARD: this BOOTSEL volume is not an RP2350 (probe still in BOOTSEL?)"
    exit 4
}

if (-not (Test-Path $Uf2)) { Write-Host "MISSING UF2: $Uf2"; exit 3 }

Copy-Item $Uf2 ("{0}\" -f $vol) -Force
Write-Host "copied payload"
Start-Sleep -Seconds 4

$t = (Get-Date).AddSeconds(40)
while ((Get-Date) -lt $t -and (Test-Path ("{0}\INFO_UF2.TXT" -f $vol))) {
    Start-Sleep -Milliseconds 500
}
Start-Sleep -Seconds 2
Write-Host "flash done, reading console"
& $Reader -Seconds $ReadSeconds

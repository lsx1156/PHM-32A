param(
    [Parameter(Mandatory=$true)][string]$Uf2,
    [Parameter(Mandatory=$true)][string]$Reader,
    [string]$Port = '',
    [int]$WaitSeconds = 120,
    [int]$ReadSeconds = 20
)

# Ask the running firmware to reboot into USB boot mode by sending 'b', then
# flash and read the console. Falls back to waiting for a manual BOOTSEL press.
$opened = $false
$names = @()
if ($Port) { $names = @($Port) } else { $names = [System.IO.Ports.SerialPort]::GetPortNames() }

foreach ($name in $names) {
    try {
        $p = New-Object System.IO.Ports.SerialPort $name, 115200, 'None', 8, 'One'
        $p.DtrEnable = $true
        $p.RtsEnable = $true
        $p.ReadTimeout = 300
        $p.Open()
        Start-Sleep -Milliseconds 600
        $probe = $p.ReadExisting()
        if ($probe -match 'PHM-32A') {
            Write-Host "bootsel request via $name"
            $p.Write("b`r`n")
            Start-Sleep -Milliseconds 1500
            $opened = $true
        }
        $p.Close()
        if ($opened) { break }
    } catch {
    }
}

if (-not $opened) { Write-Host "no PHM-32A console answered; waiting for a manual BOOTSEL press" }

$deadline = (Get-Date).AddSeconds($WaitSeconds)
$vol = $null
while ((Get-Date) -lt $deadline) {
    foreach ($d in (Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Name -match '^[A-Z]$' })) {
        if (Test-Path ("{0}:\INFO_UF2.TXT" -f $d.Name)) { $vol = "$($d.Name):"; break }
    }
    if ($vol) { break }
    Start-Sleep -Milliseconds 500
}

if (-not $vol) { Write-Host "TIMEOUT: BOOTSEL volume not found"; exit 2 }
Write-Host "BOOTSEL volume: $vol"
(Get-Content ("{0}\INFO_UF2.TXT" -f $vol) -ErrorAction SilentlyContinue) -join ' | ' | Write-Host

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

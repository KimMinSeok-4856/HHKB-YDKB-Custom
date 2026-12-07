param(
    [string]$QmkDir = "C:\Users\김민석(MinSeokKim)\vial-qmk-v5",
    [string]$ProjectDir = "C:\Users\김민석(MinSeokKim)\HHKB-YDKB-Custom",
    [string]$MsysBash = "C:\QMK_MSYS\usr\bin\bash.exe",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

Write-Host "==> Syncing custom hhkb_ble and ble51 sources into vial-qmk-v5..." -ForegroundColor Cyan
Copy-Item -Recurse -Force "$ProjectDir\firmware\mcu-qmk\hhkb_ble\*" "$QmkDir\keyboards\ydkb\hhkb_ble\"
Copy-Item -Recurse -Force "$ProjectDir\firmware\mcu-qmk\ble51\*" "$QmkDir\tmk_core\protocol\ble51\"

function Convert-ToMsysPath([string]$WinPath) {
    $p = $WinPath -replace '\\', '/'
    return [regex]::Replace($p, '^([A-Za-z]):', { param($m) '/' + $m.Groups[1].Value.ToLower() })
}

$unixQmkDir = Convert-ToMsysPath $QmkDir
$cleanCmd = if ($Clean) { "make ydkb/hhkb_ble:vial:clean && " } else { "" }

Write-Host "==> Building ydkb/hhkb_ble:vial with QMK MSYS..." -ForegroundColor Cyan
$env:MSYSTEM = "MINGW64"
& $MsysBash -lc "export PATH=/mingw64/bin:/usr/bin:`$PATH; cd '$unixQmkDir'; ${cleanCmd}make ydkb/hhkb_ble:vial -j4"
if ($LASTEXITCODE -ne 0) {
    throw "QMK build failed with exit code $LASTEXITCODE"
}

$distDir = Join-Path $ProjectDir "dist"
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

$builtBin = Join-Path $QmkDir "ydkb_hhkb_ble_vial.bin"
$finalBin = Join-Path $distDir "HHKB_BLE.BIN"

if (-not (Test-Path $builtBin)) {
    $builtBin = Join-Path $QmkDir ".build\ydkb_hhkb_ble_vial.bin"
}
if (-not (Test-Path $builtBin)) {
    throw "Could not find compiled ydkb_hhkb_ble_vial.bin file."
}

Write-Host "==> Packaging 26,624-byte LUFA-MS HHKB_BLE.BIN..." -ForegroundColor Cyan

$maxSize = 26624 # 32768 - 6144 (LUFA-MS bootloader)
$bytes = [System.IO.File]::ReadAllBytes($builtBin)
if ($bytes.Length -gt $maxSize) {
    throw "Firmware size ($($bytes.Length) bytes) exceeds LUFA-MS app limit ($maxSize bytes)!"
}

$padded = New-Object byte[] $maxSize
for ($i = 0; $i -lt $maxSize; $i++) { $padded[$i] = 0xFF }
[Array]::Copy($bytes, 0, $padded, 0, $bytes.Length)
[System.IO.File]::WriteAllBytes($finalBin, $padded)

Write-Host "==> SUCCESS! Firmware size: $($bytes.Length) / $maxSize bytes ($($maxSize - $bytes.Length) bytes free)" -ForegroundColor Green
Write-Host "==> Output: $finalBin" -ForegroundColor Green

param(
    [string]$ProjectDir = "C:\Users\김민석(MinSeokKim)\HHKB-YDKB-Custom",
    [string]$SdkDir = "C:\Users\김민석(MinSeokKim)\nRF51_SDK_10.0.0",
    [string]$MsysRoot = "C:\QMK_MSYS"
)

$ErrorActionPreference = "Stop"

# Stage into ASCII-only MSYS /tmp paths to avoid arm-none-eabi-gcc non-ASCII path issues on Windows
$stageSdk = Join-Path $MsysRoot "tmp\nrf51_sdk_10"
$stageSrc = Join-Path $MsysRoot "tmp\hhkb_ble_nrf51"

if (-not (Test-Path (Join-Path $stageSdk "components\softdevice\s110\headers\ble.h"))) {
    Write-Host "==> Staging nRF51 SDK 10.0.0 components into $stageSdk..." -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path $stageSdk | Out-Null
    Copy-Item -Recurse -Force (Join-Path $SdkDir "components") $stageSdk
}

Write-Host "==> Syncing firmware/ble-nrf51 sources into $stageSrc..." -ForegroundColor Cyan
if (Test-Path $stageSrc) { Remove-Item -Recurse -Force $stageSrc }
Copy-Item -Recurse -Force (Join-Path $ProjectDir "firmware\ble-nrf51") $stageSrc

Write-Host "==> Building nRF51822 4-slot BLE firmware with arm-none-eabi-gcc..." -ForegroundColor Cyan
$env:MSYSTEM = "MINGW64"
$bash = Join-Path $MsysRoot "usr\bin\bash.exe"
& $bash -lc "export PATH=/mingw64/bin:/usr/bin:`$PATH; cd /tmp/hhkb_ble_nrf51 && make SDK_ROOT=/tmp/nrf51_sdk_10 -j4"
if ($LASTEXITCODE -ne 0) {
    throw "nRF51822 build failed with exit code $LASTEXITCODE"
}

$distDir = Join-Path $ProjectDir "dist"
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

$builtBin = Join-Path $stageSrc "_build\hhkb_ble_4slot.bin"
$builtHex = Join-Path $stageSrc "_build\hhkb_ble_4slot.hex"
$outBin   = Join-Path $distDir "hhkb_ble_4slot.bin"
$outHex   = Join-Path $distDir "hhkb_ble_4slot.hex"
$outDat   = Join-Path $distDir "hhkb_ble_4slot_init.dat"
$outZip   = Join-Path $distDir "hhkb_ble_4slot_dfu.zip"

Copy-Item -Force $builtBin $outBin
Copy-Item -Force $builtHex $outHex

Write-Host "==> Packaging Legacy Nordic DFU v0.5 OTA zip..." -ForegroundColor Cyan
Copy-Item -Force (Join-Path $ProjectDir "scripts\pack_ble_dfu.py") (Join-Path $MsysRoot "tmp\pack_ble_dfu.py")
& $bash -lc "export PATH=/mingw64/bin:/usr/bin:`$PATH; python3 /tmp/pack_ble_dfu.py /tmp/hhkb_ble_nrf51/_build/hhkb_ble_4slot.bin /tmp/hhkb_ble_4slot_dfu.zip"
if ($LASTEXITCODE -ne 0) {
    throw "DFU packaging failed"
}
Copy-Item -Force (Join-Path $MsysRoot "tmp\hhkb_ble_4slot_dfu.zip") $outZip
Copy-Item -Force (Join-Path $MsysRoot "tmp\hhkb_ble_4slot_init.dat") $outDat

Write-Host "==> SUCCESS! Built outputs:" -ForegroundColor Green
Get-Item $outBin, $outHex, $outDat, $outZip | Select-Object Name, Length | Format-Table -AutoSize

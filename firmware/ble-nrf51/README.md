# Phase 2: nRF51822 커스텀 4슬롯 멀티페어링 BLE 펌웨어

YDKB HHKB BLE의 블루투스 칩(`nRF51822 xxAC`, `S110 v8.0.0`)용 커스텀 4슬롯 멀티페어링 펌웨어입니다.

## 핵심 특징
- **Per-Slot Static Random MAC 주소 (ZMK 방식):** 슬롯 1~4마다 고유한 MAC 주소(`base_mac[0] + slot_idx`)를 할당하여, 전환 시 이전 기기가 재연결을 가로채는 현상을 원천 차단합니다.
- **영구 슬롯 저장 (`pstorage`):** 슬롯 1~4와 Device Manager 본딩 ID를 Flash에 저장하여 전원 재시작 후에도 유지합니다.
- **Composite BLE HID:** Keyboard(Usage 최대 `0xFF` — F13~F24/JIS/한영 지원) + Mouse + Consumer Control + Battery Service(BAS) + Device Information(DIS)
- **YDKB AT 프로토콜 100% 호환 + 확장:**
  - `AT+BTSLOT=<1..4>` : 지정 슬롯으로 즉시 전환
  - `AT+BTPAIR=<1..4>` : 해당 슬롯의 기존 본딩만 삭제 후 신규 페어링 모드 진입
  - `AT+BTSTAT` : `<active_slot>,<connected>` 조회
  - `AT+DFU` : Legacy Nordic DFU 부트로더 즉시 진입 (`GPREGRET=0xB1`)
- **내장 BLE DFU OTA 서비스:** `ble_dfu` + `dfu_app_handler` 탑재로 nRF Connect / Bluefruit LE Connect 앱을 통한 무선 업데이트 및 순정 복구(`reference/blefriend32_ydkb_0.8.2_nrftool.zip`) 지원

## 검증된 하드웨어 설정 (`ydkb_nrf51_0.8.2t.bin` 디스어셈블리 기반)
- **Flash / RAM:** `0x00018000` 시작 (S110 v8.0.0), 초기 SP `0x20008000` (32KB RAM)
- **LFCLK:** `NRF_CLOCK_LFCLKSRC_RC_250_PPM_250MS_CALIBRATION` (enum `9`)
- **UART0:** `RX=P0.11`, `TX=P0.09` (`76800 bps` 기본, `AT+BAUDRATE=` 동적 변경 지원)
- **배터리 ADC:** `AIN6` (`P0.05`, `AT+HWADC=6`)

## 빌드 방법 (Windows + QMK MSYS + nRF51 SDK 10.0.0)
```powershell
.\scripts\build_ble.ps1
```
출력 파일:
- `dist/hhkb_ble_4slot.bin` / `dist/hhkb_ble_4slot.hex`
- `dist/hhkb_ble_4slot_dfu.zip` (nRF Connect용 Legacy DFU v0.5 OTA 패키지)

## 플래싱 전 필수 안전 체크리스트
1. **SWD 복구 장비 준비 권장:** 최초 실물 보드 실험 전 ST-Link V2 또는 J-Link 디버거를 확보해 두면 예기치 않은 DFU 진입 실패 시에도 안전하게 복구할 수 있습니다.
2. **Phase 1 MCU 펌웨어 먼저 적용:** `dist/HHKB_BLE.BIN`을 먼저 올려 `LShift+RShift+1~4` 및 Vial `BT 1~4` 동작을 준비한 뒤, `dist/hhkb_ble_4slot_dfu.zip`을 nRF Connect(Android)로 OTA 업데이트하세요.
3. **순정 복구 파일:** `reference/blefriend32_ydkb_0.8.2_nrftool.zip`

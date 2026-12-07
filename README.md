# HHKB-YDKB-Custom

HHKB Professional 2 + YDKB BLE 컨트롤러 하드웨어를 기반으로, 순정 펌웨어의 한계를 넘어 **직접 커스텀 펌웨어를 개발하고 튜닝**하는 프로젝트입니다.

## 프로젝트 목표

1. **Phase 1 — 메인 MCU (`ATmega32U4`) 커스텀 Vial-QMK 펌웨어**
   - `yangdigi/vial-qmk-v5` (`ava` 브랜치) 기반 `hhkb_ble` 소스 커스터마이징
   - VIA / Vial 실시간 키매핑 지원 유지 (`Fn + RAlt = Right Ctrl` 등 개인화 키맵 내장)
   - 공식 Vial 펌웨어에서 제외된 블루투스 기기 전환, 시스템 제어(`send_system`), LED 및 절전 로직 개선
   - 기존 `LUFA-MS` 부트로더(`HHKB_BLE.BIN` 드래그 앤 드롭) 호환 유지로 안전한 플래싱/복구 보장

2. **Phase 2 — BLE 모듈 (`nRF51822`) 커스텀 4슬롯 멀티페어링 펌웨어 *(도전 과제)***
   - 기존 Adafruit Bluefruit LE (`blefriend32`) 펌웨어의 한계(고정 슬롯 전환 불가) 돌파
   - Nordic nRF5 SDK (S110/S130 SoftDevice) 기반 커스텀 BLE HID + UART AT 파서 + 4슬롯 멀티페어링(Whitelist/Peer 관리) 구현
   - Phase 1의 QMK 펌웨어와 커스텀 AT 프로토콜(`AT+BTSLOT=1~4`)로 연동

## 디렉토리 구조

```text
HHKB-YDKB-Custom/
├── app/
│   └── index.html             # 전용 WebHID GUI 설정 프로그램 (키매핑 + 4슬롯 레이아웃 관리)
├── docs/
│   ├── architecture.md        # 하드웨어/칩셋/UART 프로토콜/부트로더 분석 문서
│   └── multipairing-spec.md   # 2-Layer 멀티페어링 프로토콜 및 커스텀 키코드 명세
├── firmware/
│   ├── mcu-qmk/               # ATmega32U4 커스텀 Vial-QMK 소스 (hhkb_ble + ble51)
│   └── ble-nrf51/             # nRF51822 4슬롯 커스텀 BLE 펌웨어 링커/설계
├── scripts/
│   ├── build_mcu.ps1          # QMK MSYS 기반 HHKB_BLE.BIN 원클릭 빌드 스크립트
│   ├── build_ble.ps1          # nRF51822 4슬롯 커스텀 BLE 펌웨어 빌드 + DFU zip 패키징
│   ├── pack_ble_dfu.py        # nRF51822 Legacy DFU v0.5 OTA zip 패키저 (CRC16 검증 완료)
│   └── run_app.ps1            # 전용 WebHID 설정 앱 로컬 실행 런처 (http://localhost:8765)
├── dist/
│   ├── HHKB_BLE.BIN           # Phase 1: 커스텀 MCU 펌웨어 (26,624B LUFA-MS 포맷)
│   ├── hhkb_ble_4slot.bin     # Phase 2: nRF51822 4슬롯 커스텀 BLE 바이너리 (27,232B)
│   ├── hhkb_ble_4slot.hex     # Phase 2: nRF51822 Intel HEX (0x00018000 / SP 0x20008000)
│   ├── hhkb_ble_4slot_init.dat# Phase 2: iOS/macOS Bluefruit LE Connect용 16B init.dat
│   └── hhkb_ble_4slot_dfu.zip # Phase 2: Android nRF Connect용 OTA DFU 패키지
└── reference/                 # 순정 복구용 공식 Vial/YDKB/BLE 0.8.2 백업
```

## 전용 WebBLE / WebHID GUI 설정 프로그램 실행

```powershell
.\scripts\run_app.ps1
```
Chrome 또는 Edge에서 `http://localhost:8765/`가 열립니다:
- **무선 키맵 편집 (Web Bluetooth):** USB 케이블 없이 블루투스로 연결된 상태에서 실시간으로 키맵/레이어/슬롯 설정 변경 (`nRF51822` NUS GATT `6E400001-...` ↔ `ATmega32U4` UART 브리지)
- **유선 키맵 편집 (WebHID):** USB 연결 시 `0x9D5B:0x19C0` Raw HID로 동일하게 편집
- **현재 슬롯 집중 UI:** 현재 연결된 BLE 슬롯 번호(`Slot 1~4`)와 해당 슬롯의 기본 레이아웃만 깔끔하게 표시하며, 필요 시 1~4 버튼으로 즉시 전환 가능
- **오프라인 데모 모드:** 보드 미연결 상태에서도 미리 키맵을 설계해 JSON 백업/복원 가능

## Phase 1 커스텀 Vial-QMK 빌드 및 단축키

### 빌드 방법 (Windows + QMK MSYS)
```powershell
.\scripts\build_mcu.ps1
```
생성된 `dist/HHKB_BLE.BIN`을 부트로더 모드(`Esc` 누른 채 USB 연결)의 `HHKB_BLE` 드라이브에 덮어쓰기하면 즉시 적용됩니다.

## Phase 2 nRF51822 4슬롯 커스텀 BLE 펌웨어 빌드

### 빌드 방법 (Windows + QMK MSYS + nRF51 SDK 10.0.0)
```powershell
.\scripts\build_ble.ps1
```
생성된 `dist/hhkb_ble_4slot_dfu.zip`은 Legacy Nordic DFU v0.5 규격이며, 자세한 안전 체크리스트와 아키텍처는 [firmware/ble-nrf51/README.md](firmware/ble-nrf51/README.md)를 참고하세요.

### 추가된 멀티페어링 및 커스텀 기능
- **`Fn + RAlt` = `Right Ctrl`** 기본 키맵 내장 (Vial/VIA로 언제든 실시간 변경 가능)
- **`Fn + Q`** (`USER00` / `LShift+RShift+U`): USB ↔ 블루투스 전환
- **`Fn + W`** (`USER05` / `LShift+RShift+D`): 블루투스 기기 전환 (A ↔ B, `LCtrl` 동시 입력 시 검색 모드 ON)
- **`LShift + RShift + 1~4`** (`USER06~09` = `BT 1~4`): 4슬롯 전환 (`LCtrl` 동시 입력 시 슬롯 페어링, 순정 Adafruit BLE에서는 자동으로 기기 전환 폴백)

## 참고 리포지토리

- [ydkb/ydkb.github.io](https://github.com/ydkb/ydkb.github.io) — YDKB 공식 문서, 베이스 바이너리 및 Vial 배포본
- [yangdigi/vial-qmk-v5 (ava)](https://github.com/yangdigi/vial-qmk-v5/tree/ava/keyboards/ydkb/hhkb_ble) — YDKB 공식 Vial-QMK 오픈소스

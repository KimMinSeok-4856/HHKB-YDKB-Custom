# YDKB HHKB BLE 하드웨어 & 펌웨어 아키텍처 분석

`yangdigi/vial-qmk-v5` (`keyboards/ydkb/hhkb_ble`, `tmk_core/protocol/ble51`) 및 `ydkb.github.io` 공식 문서 분석을 기반으로 정리한 기술 명세입니다.

---

## 1. 하드웨어 구성 (듀얼 칩 구조)

```text
[HHKB Pro 2 Matrix (9x8)]
        │
        ▼
┌───────────────────────────────────────────┐
│ Main MCU: ATmega32U4 (8MHz, 3.3V)         │
│ - Bootloader: LUFA-MS (6KB, 26KB app)     │
│ - USB VID/PID: 0x9D5B / 0x19C0            │
│ - USB-BT Toggle / Matrix Scan / Vial-QMK  │
└───────────────────┬───────────────────────┘
                    │ USART1 (76800 bps, 2x speed, AT Commands)
                    │ Power Control: PORTD5 (Low = ON, High = OFF)
                    ▼
┌───────────────────────────────────────────┐
│ BLE Module: nRF51822 (xxAC: 256KB/32KB)   │
│ - Stock FW: Adafruit Bluefruit LE 0.8.1/2 │
│ - SoftDevice: S110                        │
│ - OTA DFU 지원 (Bluefruit / nRF Connect)  │
└───────────────────────────────────────────┘
```

---

## 2. 주요 하드웨어 핀맵 (ATmega32U4 기준)

| 기능 | 포트 / 핀 | 동작 설명 |
| :--- | :--- | :--- |
| **BLE 전원 제어** | `PORTD5` | `LOW(0)` = BLE ON, `HIGH(1)` = BLE OFF / Reset (`100ms` 토글) |
| **충전 상태 감지** | `PINF6` | `LOW(0)` = 충전 중 (`~PINF & (1<<6)`) |
| **내부 USB 허브 전원** | `DDRF7` | 토글로 내부 USB 포트 전원 On/Off (`USER04`) |
| **LED 1 / 2 / 3** | `PF4`, `PF1`, `PF0` | CapsLock / Layer1 / Layer2 상태 표시 |
| **BLE UART 통신** | `USART1` | 초기 `9600 bps` 핸드셰이크 후 `76800 bps` 전환 |

---

## 3. ATmega32U4 ↔ nRF51822 UART AT 프로토콜

기존 `ble51.c` / `ble51_task.c`에서 사용하는 핵심 AT 명령어:

| 용도 | AT 명령어 | 비고 |
| :--- | :--- | :--- |
| 키보드 리포트 전송 | `AT+BLEKEYBOARDCODE=MM-00-K0-K1-K2-K3-K4-K5\n` | 6KRO 8바이트 리포트 |
| 마우스 이동 / 버튼 | `AT+BLEHIDMOUSEMOVE=x,y,v,h\n` / `AT+BLEHIDMOUSEBUTTON=b\n` | |
| 미디어/컨슈머 키 | `AT+BLEHIDCONTROLKEY=<code_dec>\n` | 볼륨/밝기 등 |
| 시스템 키(Power/Sleep) | *(미구현 — `send_system()` 비어 있음)* | Phase 1 개선 후보 |
| 연결 상태 확인 | `AT+GAPGETCONN\n` | `'1'` 연결 / `'0'` 미연결 |
| 검색 모드 ON / OFF | `AT+GAPSETADVDATA=02-01-06\n` / `02-01-04\n` | `LShift+RShift+I` / `O` |
| 본딩 초기화 | `AT+GAPDELBONDS\n` + `ATZ\n` | `LShift+RShift+LCtrl+R` |
| 배터리 전압 측정 | `AT+HWADC=6\n` | nRF51822 ADC 채널 6 |
| 배터리 서비스 갱신 | `AT+GATTCHAR=1,<pct>\n` 또는 `AT+BLEBATTVAL=<pct>\n` | macOS/Win 배터리 표시 |

---

## 4. 플래싱 및 복구 방식

### ATmega32U4 (메인 MCU)
- **진입 방법:** 좌상단 `Esc` 키를 누른 채 USB 연결 (또는 `LShift + RShift + LCtrl + B`)
- **방식:** `HHKB_BLE` 이동식 디스크(LUFA-MS)에 `.bin` 파일 덮어쓰기
- **안전성:** 부트로더 영역(6KB)을 건드리지 않으므로, 문제 시 `reference/ydkb_hhkb_ble_vial.zip`의 순정 `.bin`으로 즉시 복구 가능

### nRF51822 (BLE 모듈)
- **칩셋/메모리 맵 & 핀맵 (실제 `ydkb_nrf51_0.8.2t.bin` 디스어셈블리 검증 완료):**
  - 칩셋: `nRF51822 xxAC` (Flash `256KB`, RAM `32KB`, 초기 SP `0x20008000`)
  - SoftDevice: `S110 v8.0.0` (Application 시작 주소: **`0x00018000`**, LFCLK enum = **`9`** / `NRF_CLOCK_LFCLKSRC_RC_250_PPM_250MS_CALIBRATION`)
  - 부트로더: Legacy Nordic DFU v0.5 (**암호화 서명 잠금 없음**, 14바이트 `.dat` + CRC16 검증만 사용)
  - **UART0 핀맵 (`0x1CC68` 실측):** `RX=P0.11`, `TX=P0.09`, `RTS=P0.08`, `CTS=P0.10`
  - **배터리 ADC:** `AT+HWADC=6` (`AIN6` = `P0.05`)
- **OTA 방식:** Bluefruit LE Connect (iOS/macOS) 또는 nRF Connect (Android)로 DFU 패키지(`.hex` + `.dat` / `.zip`) 무선 업데이트
- **주의:** 커스텀 BLE 펌웨어 실험 전 반드시 SWD 복구용 디버거(ST-Link V2 또는 J-Link) 확보 필요

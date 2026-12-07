# HHKB-YDKB-Custom 멀티페어링 설계 명세서

## 1. 핵심 설계 원칙: 2-Layer 호환 아키텍처

ATmega32U4(QMK) 펌웨어 하나로 **기존 Adafruit BLE 0.8.1/0.8.2 모듈**과 **Phase 2 커스텀 nRF51822 4슬롯 모듈**을 모두 지원하도록 **Smart Fallback 프로토콜**을 적용합니다.

---

## 2. UART 확장 프로토콜 (ATmega32U4 ↔ nRF51822)

### 기존 Adafruit 호환 명령어
- `AT+GAPDISCONNECT\n` : 현재 연결된 호스트 연결 해제 → 대기 중인 다른 페어링 기기로 전환 (A ↔ B)
- `AT+GAPDELBONDS\n` : 모든 본딩 초기화
- `AT+GAPSETADVDATA=02-01-06\n` / `02-01-04\n` : 검색 허용 ON / OFF

### Phase 2 커스텀 4슬롯 확장 명령어 (nRF51822 커스텀 펌웨어용)
- `AT+BTSLOT=<1..4>\n` : 지정 슬롯(1~4)으로 즉시 전환 (Whitelist 기반 광고/연결)
- `AT+BTPAIR=<1..4>\n` : 지정 슬롯(1~4)의 기존 본딩을 지우고 신규 페어링 모드 진입
- `AT+BTSTAT\n` : 현재 활성 슬롯 번호 및 연결 상태 조회 (`<slot>,<connected>`)

### Smart Fallback 동작 (QMK 측)
1. `BT 1~4` 입력 시 `AT+BTSLOT=<N>\n` 전송
2. BLE 모듈 응답이 `"OK"` (Phase 2 커스텀 BLE 펌웨어) → 지정 슬롯 전환 완료
3. BLE 모듈 응답이 `"ERROR"` (순정 Adafruit 0.8.1/0.8.2) → 자동으로 `AT+GAPDISCONNECT\n` 실행하여 기기 전환(A ↔ B) 수행

---

## 3. Vial / VIA 커스텀 키코드 확장 (`USER00` ~ `USER09`)

| 키코드 | Vial 표시명 | 기본 기능 | `LCtrl` 동시 입력 시 |
| :--- | :--- | :--- | :--- |
| `USER00` | `BT/USB` | USB ↔ 블루투스 전환 (`LShift+RShift+U`) | - |
| `USER01` | `BLERST` | 키보드 재시작 (`LShift+RShift+B`) | 부트로더(플래시) 진입 |
| `USER02` | `BAT%` | 배터리 잔량 텍스트 출력 (`LShift+RShift+V`) | - |
| `USER03` | `LkMode` | Lock Mode 진입 (`F+J`로만 기상) | - |
| `USER04` | `i.USB` | 내부 USB 포트 전원 토글 | - |
| `USER05` | `BT_SW` | **블루투스 기기 전환** (현재 기기 해제 → 다음 기기 연결) | 검색 모드 강제 ON |
| `USER06` | `BT 1` | **블루투스 슬롯 1 전환** (순정 BLE 시 `BT_SW` 폴백) | 슬롯 1 페어링(`AT+BTPAIR=1`) |
| `USER07` | `BT 2` | **블루투스 슬롯 2 전환** (순정 BLE 시 `BT_SW` 폴백) | 슬롯 2 페어링(`AT+BTPAIR=2`) |
| `USER08` | `BT 3` | **블루투스 슬롯 3 전환** (순정 BLE 시 `BT_SW` 폴백) | 슬롯 3 페어링(`AT+BTPAIR=3`) |
| `USER09` | `BT 4` | **블루투스 슬롯 4 전환** (순정 BLE 시 `BT_SW` 폴백) | 슬롯 4 페어링(`AT+BTPAIR=4`) |

---

## 4. Phase 2 (`nRF51822` 4슬롯 커스텀 BLE 펌웨어) 기술 요건

### 확인된 타겟 하드웨어 (실제 `blefriend32_ydkb_0.8.2` 분석 결과)
- **SoC:** Nordic `nRF51822 xxAC` (Flash `256KB`, RAM `32KB`, 초기 SP `0x20008000`)
- **SoftDevice:** `S110 v8.0.0` (App 시작 주소: `0x00018000`)
- **OTA DFU:** Legacy Nordic DFU v0.5 (서명 잠금 없음, 14B `.dat` + CRC16)
- **UART:** `76800 bps` (부팅 직후 `9600 bps` 핸드셰이크 호환 가능), `TXO=P0.09`, `RXI=P0.10` (실물 보드 확인 필요)

### 4슬롯 전환 메커니즘 (nRF51 S110 기준)
1. Flash 영구 저장소(`pstorage`)에 슬롯 인덱스 `1..4`별로 Peer Address / IRK / LTK 매핑 테이블 유지
2. `AT+BTSLOT=N` 수신 시:
   - 현재 연결(`sd_ble_gap_disconnect`) 종료
   - 활성 슬롯을 `N`으로 변경
   - `N`번 슬롯에 저장된 Peer만 포함하는 Whitelist로 광고(`BLE_GAP_ADV_FP_FILTER_BOTH`) 시작 → 다른 페어링 기기가 켜져 있어도 **오직 N번 기기만 연결**
3. `AT+BTPAIR=N` 수신 시:
   - `N`번 슬롯의 기존 본딩 정보만 삭제
   - Whitelist 없는 일반 광고(`BLE_GAP_ADV_FP_ANY`)로 새 기기 페어링 수락 후 슬롯 `N`에 저장
4. **필수 안전장치:**
   - BLE DFU Service를 앱에 항상 포함시켜 무선 복구 경로 확보
   - 실물 보드 적용 전 SWD 핀(SWDIO/SWDCLK) + ST-Link V2/J-Link 백업/복구 검증

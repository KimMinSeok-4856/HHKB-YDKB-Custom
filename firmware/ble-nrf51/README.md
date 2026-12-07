# Phase 2: nRF51822 커스텀 4슬롯 멀티페어링 BLE 펌웨어 (설계 초안)

## 배경
YDKB HHKB BLE의 기본 블루투스 모듈(`nRF51822` xxAC, 256KB Flash / 32KB RAM)은 Adafruit Bluefruit LE (`0.8.1` / `0.8.2`) 펌웨어를 사용합니다.  
Adafruit 펌웨어는 고정 슬롯(1~4번) 지정 전환을 지원하지 않아 다기기 전환에 한계가 있습니다.

## 목표 기능
1. **4개 독립 호스트 슬롯 (`Slot 1 ~ 4`)**
   - Peer/Bonding 테이블에 호스트 4대 독립 저장
   - Whitelist + Directed/Filtered Advertising으로 지정 슬롯 즉시 연결 전환
2. **기존 AT 프로토콜 호환 + 확장 명령어**
   - 기존 `AT+BLEKEYBOARDCODE`, `AT+BLEHIDCONTROLKEY`, `AT+HWADC=6` 등 유지
   - 확장 명령어 추가:
     - `AT+BTSLOT=<1..4>` : 지정 슬롯으로 즉시 전환
     - `AT+BTPAIR=<1..4>` : 지정 슬롯 페어링 모드 진입(기존 슬롯 본딩 교체)
     - `AT+BTSTAT` : 현재 활성 슬롯 번호 및 연결 상태 반환
3. **안전장치**
   - BLE DFU OTA 서비스 내장 (무선 업데이트/복구 지원)
   - 실험 전 보드 SWD 핀맵 확인 및 ST-Link/J-Link 복구 환경 검증 필수

## 착수 전 확인 사항
- [ ] 실물 YDKB 보드 도착 후 BLE 모듈 칩셋 모델명 및 SWD 패드 위치 확인
- [ ] `blefriend32` UART 핀맵(TX, RX, CTS, RTS, ADC6) 실측/교차검증
- [ ] ST-Link V2 / J-Link로 기존 Flash 백업 가능 여부 확인

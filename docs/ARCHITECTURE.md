# 아키텍처 및 개발 가이드

`smalltv-ultra-kr-desk` 펌웨어의 하드웨어 구성, 모듈 구조, 제로 플리커(Zero-Flicker) 렌더링 설계, 메모리 최적화, API·프로토콜 및 빌드·배포 과정을 정리한 문서입니다.

---

## 1. 하드웨어 사양 및 핀맵

| 항목 | 사양 |
|---|---|
| MCU | ESP8266 (ESP-12F / `esp12e`, 160 MHz, 80 KB RAM) |
| Flash / FS | 4 MB Flash (`eagle.flash.4m2m.ld`, LittleFS 2 MB) |
| 디스플레이 | ST7789 240×240 IPS (`TFT_INVERSION_ON=1`, 기본 BGR) |
| SPI 설정 | `40 MHz`, `SPI_MODE3` |
| LCD 핀맵 | `TFT_CS = -1`, `TFT_DC = GPIO0`, `TFT_RST = GPIO2` |
| 백라이트 | `GPIO5` (Active-LOW PWM, `1 kHz`, 범위 `0~255`) |

---

## 2. 시스템 전체 아키텍처

```mermaid
---
config:
  flowchart:
    padding: 18
    wrappingWidth: 300
  themeVariables:
    fontFamily: "'Malgun Gothic', 'Apple SD Gothic Neo', 'Noto Sans KR', sans-serif"
    fontSize: "13px"
---
flowchart TD
    Main["main.cpp<br/>(setup / loop)"] --> Config["config.cpp<br/>(/config.json)"]
    Main --> Web["web_server.cpp<br/>(HTTP 80 / OTA / Web UI)"]
    Main --> Weather["weather.cpp<br/>(KMA APIHub / Open-Meteo)"]
    Main --> Nas["nas_monitor.cpp<br/>(UDP 4210 / 4211)"]
    Main --> Display["display_ui.cpp<br/>(TFT_eSPI / LittleFS VLW)"]

    Config -.-> Weather
    Config -.-> Nas
    Config -.-> Display
    Web -.-> Config
    Web -.-> Weather
    Web -.-> Display
    Weather --> Display
    Nas --> Display
    FS[("LittleFS 2MB<br/>(/config.json, /fonts/*.vlw)")] <--> Config
    FS <--> Display
    FS <--> Web
```

- 부팅 시 LittleFS를 마운트하고 `/config.json`을 로드합니다. (순정 펌웨어에서 처음 넘어온 경우 자동 포맷)
- 저장된 Wi-Fi 설정이 없으면 ESP8266 SDK에 남아 있는 기존 Wi-Fi 자격 증명으로 자동 재연결을 시도하며, 실패 시 `SmallTV-Clock` AP(캡티브 포털 `http://192.168.4.1`)로 진입합니다.

---

## 3. 디렉터리 및 모듈 구성

```text
├── .github/workflows/
│   └── release.yml         # GitHub Actions 자동 빌드 & Releases 배포
├── docs/
│   ├── ARCHITECTURE.md     # 아키텍처 및 개발 가이드 (이 문서)
│   └── SETUP_GUIDE.md      # 기상청 API / NAS 연동 / FAQ / 순정 복구
├── LICENSE                 # MIT License
├── platformio.ini          # PlatformIO 빌드 설정 (ESP8266 160MHz, 4MB/2MB LittleFS, ST7789)
├── include/                # 헤더 및 자동 생성 폰트/웹 UI PROGMEM 에셋
├── src/                    # 펌웨어 소스 코드
├── web/index.html          # 반응형 한국어 웹 설정 UI (+ 브라우저 TTF→VLW 변환기)
├── tools/                  # 빌드 후크, 에셋 패킹 및 폰트 변환 도구
├── fonts_presets/          # 미리 변환된 .vlw 폰트 프리셋 15종
└── server/hostinfo_serial.py # NAS/서버 상태 전송 스크립트 (시놀로지 볼륨 지원)
```

### `src/` 모듈별 역할

| 파일 | 역할 |
|---|---|
| `src/main.cpp` | 초기화, Wi-Fi/AP 전환, NTP(`KST-9`), mDNS, ArduinoOTA, 메인 루프 스케줄링 |
| `src/config.cpp` | `AppConfig` JSON 직렬화/역직렬화, LittleFS `/config.json` 저장·로드·초기화, RGB565 변환 |
| `src/weather.cpp` | 기상청 APIHub 스트리밍 파서·격자 변환 및 Open-Meteo 연동, 정시 롤오버 갱신 |
| `src/nas_monitor.cpp` | `MyHostinfo` 호환 UDP `4211` 비콘 송신 및 UDP `4210` `HOST`/`LIST` 패킷 수신·만료 관리 |
| `src/display_ui.cpp` | 테마 3종·NAS 화면·부팅/AP/OTA 화면 렌더링, 백라이트 제어, `.vlw` 검증 및 부분 갱신 |
| `src/web_server.cpp` | gzipped 웹 UI 서빙, REST API, `.vlw` 업로드/삭제, Web OTA(`/update`), 캡티브 포털 리다이렉트 |

### `tools/` 스크립트 역할

| 파일 | 역할 |
|---|---|
| `tools/patch_tft_littlefs.py` | PlatformIO pre-script: `TFT_eSPI`의 `Smooth_font`를 `SPIFFS` → `LittleFS`로 자동 패치 |
| `tools/export_release.py` | PlatformIO post-script: 빌드 산출물을 로컬 `release/`에 `.bin` 및 `.bin.gz`로 출력 및 MD5 표시 |
| `tools/pack_web.py` | `web/index.html`을 gzip(레벨 9) 압축해 PROGMEM 헤더(`include/web_index_gz.h`)로 생성 |
| `tools/ttf_to_vlw.py` | TTF/OTF 폰트를 TFT_eSPI `.vlw` v11 및 기본 내장 PROGMEM 헤더로 변환 |
| `tools/preview_screen.py` | 240×240 테마 3종 PC 미리보기 이미지(`preview_themes.png`) 생성 |

---

## 4. 제로 플리커(Zero-Flicker) 렌더링 설계

`ST7789` 240×240 화면을 SPI로 매번 지우고 다시 그리면 눈에 띄는 깜빡임이 발생합니다. 이를 방지하기 위해 모든 동적 영역에 캐시 기반 부분 갱신을 적용했습니다.

- **시계 (`drawUniformClockAt`)**: `"88:88"`과 `":88"` 폭을 기준으로 X 좌표를 고정해 숫자 너비가 달라져도 좌우 흔들림이 없으며, 변경된 시·분 또는 초(`:SS`) 영역만 `setTextPadding`으로 제자리 갱신합니다.
- **날씨 (테마 3종 전체)**: `wxIntervalMin`(기본 10분) 주기 갱신 시 값이 동일하면 0픽셀도 다시 그리지 않습니다.
  - `WxCardMode`로 꺼짐/로딩/정상 상태를 구분합니다.
  - 테마 0(오늘 날씨): 아이콘, 상단(현재 기온+날씨 설명), 최저/최고 기온, 하단 상세 문구를 각각 캐시해 바뀐 부분만 갱신합니다.
  - 테마 1(4시간 예보): 상단 바(지역명 고정, 우측 최저/최고·현재 기온 분리 갱신)와 4개 시간 열(`HourlyCellCache`)을 독립적으로 비교해 바뀐 시간·아이콘·온도·강수확률만 갱신합니다.
  - 테마 2(미니멀): 한 줄 날씨 문구와 색상 변경 시에만 `setTextPadding`으로 덮어씁니다.
- **수동 새로고침 (`/api/weather/refresh`)**: `displayInvalidateAll()` 전체 화면 무효화를 호출하지 않고 위 증분 갱신 경로를 그대로 사용합니다.
- **NAS 모니터 (`renderNasHostView`)**: 패킷 시퀀스(`seq`)와 행별 캐시(`s_lastNasRows`)를 비교해 바뀐 텍스트와 분할 게이지 바(채움/배경)만 갱신합니다.
- **백라이트 (`displayUpdateBrightness`)**: `s_lastBlPwm` 캐시로 목표 PWM 값이 바뀔 때만 `analogWrite(PIN_BL, ...)`를 호출합니다.

---

## 5. ESP8266 메모리 · 플래시 최적화

- **기상청 JSON 스트리밍 파서 (`streamKmaItems`)**: ESP8266 80 KB RAM 환경에서 `getVilageFcst` 대용량 응답을 통째로 적재하지 않고, `http.useHTTP10(true)`(청크 전송 방지) 상태에서 `{...}` 객체 하나씩 384바이트 스택 버퍼(`objBuf`)로 읽어 즉시 파싱합니다.
- **위경도 → 기상청 격자 변환 & 일일 캐시**: Lambert Conformal Conic 투영으로 `(lat, lon)`을 `(nx, ny)`로 변환하며, `TMN`/`TMX`(02:00 발표)는 하루·격자당 1회만 조회해 캐시합니다.
- **웹 UI gzip 임베딩**: `web/index.html`(약 39 KB)을 `tools/pack_web.py`로 압축해 `include/web_index_gz.h`(약 13 KB, `PROGMEM`)로 포함하고 `Content-Encoding: gzip`으로 응답합니다.
- **`.vlw` 폰트 사전 검증 (`displayValidateVlw`)**: 업로드 및 로드 전에 파일 크기(`24 B ~ 400 KB`), VLW v11 버전, 글자 수(최대 1,200자), 폰트 크기(`8~96 px`), 테이블 길이를 검증합니다.
- **`TFT_eSPI` LittleFS 자동 패치**: `tools/patch_tft_littlefs.py`가 `TFT_eSPI_ESP8266.h`, `Smooth_font.h`, `Smooth_font.cpp`를 수정해 `SPIFFS` 대신 `LittleFS`를 사용하도록 맞춥니다.

---

## 6. 네트워크 · 웹 API · 프로토콜 요약

### NTP 시간 동기화
- 시간대: `KST-9` (한국 표준시 UTC+9 고정, 서머타임 없음)
- 서버: 1차 `ntp.kriss.re.kr`(KRISS) · 2차 `kr.pool.ntp.org` · 3차 `time.google.com`

### 웹 API 엔드포인트 (HTTP `80`)

| 메서드 | 경로 | 설명 |
|---|---|---|
| `GET` | `/` | gzip 압축된 한국어 웹 설정 UI |
| `GET` / `POST` | `/api/config` | 설정 조회(비밀키 마스킹) / JSON 저장 및 즉시 적용 |
| `GET` | `/api/status` | 현재 시각, 날씨, 연결된 NAS 목록, 여유 RAM/LittleFS |
| `POST` | `/api/weather/refresh` | 날씨 즉시 새로고침 (부분 갱신) |
| `GET` | `/api/fonts` | LittleFS `/fonts/` 내 `.vlw` 목록 |
| `POST` | `/api/fonts/upload` | 커스텀 `.vlw` 업로드 및 검증 |
| `POST` | `/api/fonts/delete` | 커스텀 `.vlw` 삭제 |
| `POST` | `/api/view?v=0\|1` | 화면 강제 전환 (`0`=시계, `1`=NAS) |
| `POST` | `/api/theme?t=0\|1\|2` | 시계 테마 즉시 전환 |
| `POST` | `/api/reboot`, `/api/reset` | 기기 재부팅 / 설정 초기화 후 재부팅 |
| `GET` / `POST` | `/update` | Web OTA 펌웨어 업로드(`.bin` / `.bin.gz`) |

### NAS UDP 프로토콜 (`MyHostinfo` 호환)
- **비콘 송신 (UDP `4211`)**: 5초마다 서브넷 브로드캐스트(및 설정된 유니캐스트 IP)로 `DISPLAY <devId>\n` 전송
- **상태 수신 (UDP `4210`)**: `HOST <name>|<ip>|...` 및 `LIST <name>|<page>/<total>|...` 패킷 파싱
- **제한 및 만료**: 최대 `6대`(`NAS_MAX_HOSTS`), 호스트당 목록 `4쪽`(`NAS_MAX_PAGES`), 호스트 만료 `25초`(`NAS_STALE_MS`), 목록 만료 `60초`(`NAS_LIST_TTL_MS`)

---

## 7. 로컬 빌드 및 GitHub Releases 배포

### 로컬 빌드 (Python 3 + PlatformIO)
```bash
git clone https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk.git
cd smalltv-ultra-kr-desk

# 1. 기본 내장 폰트 재생성 (선택)
python tools/ttf_to_vlw.py --defaults

# 2. web/index.html 수정 시 gzip 헤더 갱신
python tools/pack_web.py

# 3. 펌웨어 빌드 (로컬 release/ 폴더에 .bin / .bin.gz 자동 생성, git 미추적)
python -m platformio run -e smalltv_ultra
```

### GitHub Releases 자동 배포
`.github/workflows/release.yml` 워크플로우가 `v*` 태그 푸시 또는 GitHub Actions 탭의 **Release Firmware** 수동 실행(`workflow_dispatch`)을 감지해 GitHub 서버에서 새로 빌드한 뒤 아래 3개 파일을 Releases에 자동 첨부합니다.

- `smalltv-ultra-kr.bin` (커스텀 펌웨어 업데이트용)
- `smalltv-ultra-kr.bin.gz` (순정 펌웨어 첫 설치용)
- `SHA256SUMS.txt` (GitHub 빌드 산출물 기준 SHA-256 체크섬)

```bash
git tag v1.0.1
git push origin v1.0.1
```

> `**.md`, `docs/**`, `LICENSE`, `preview_*.png` 파일만 수정해 `main` 브랜치나 PR에 푸시할 때는 `paths-ignore` 규칙으로 불필요한 펌웨어 빌드를 건너뜁니다.

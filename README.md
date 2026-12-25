# smalltv-ultra-kr-desk

**GeekMagic SmallTV-Ultra (ESP8266 / ESP-12F, 240×240 ST7789 IPS)** 전용 비공식 한국어 커스텀 시계 & NAS 모니터 펌웨어입니다.  
분해나 납땜 없이 **Wi-Fi OTA**만으로 설치할 수 있으며, PC 없이 단독으로 동작하는 한국어 시계·기상청 날씨 대시보드와 실시간 **NAS / 서버 모니터링**을 함께 제공합니다.

![테마 3종 미리보기](preview_themes.png)

> **지원 기기:** `SmallTV-Ultra` (ESP8266 기반, `http://<기기 IP>/v.json`에서 `"m": "SmallTV-Ultra"` 확인)  
> ⚠️ ESP32-C2(SDC2) 신판이나 ESP32 기반 모델(Pro 등)에는 올리지 마세요.

---

## 주요 기능

### 1. 한국어 시계 & 3가지 테마 (+ 자동 순환)
- **균일폭 대형 시·분·초 (`HH:MM:SS`)**: 7-세그먼트 `DS-Digital Bold`(62px) 기본 내장, 숫자 폭 균일화(Tabular) + 초·날씨 변경 항목만 깜빡임 없이 부분 갱신
- **한국어 날짜**: `2026년 12월 18일 금` 형식 (토요일 파랑 / 일요일 빨강)
- **3가지 테두리 없는 깔끔한 테마** (웹 UI 원클릭 전환 & 선택한 테마 자동 순환 지원)
  1. **오늘 날씨 시계**: 대형 시·분·초 + 오늘 날씨(벡터 아이콘·현재 기온·최저/최고·체감·습도·강수확률)
  2. **시간대별 4시간 예보**: 상단 지역명·현재 기온·오늘 최저/최고 + 대형 시·분·초 + 하단 향후 4시간 예보(시간·아이콘·예상 기온·강수확률)
  3. **미니멀 시계**: 포인트 라인 + 날짜 + 중앙 대형 시·분·초 + 한 줄 날씨
- **한국 표준시 NTP (중국 서버 미경유)**: 1차 `ntp.kriss.re.kr`(한국표준과학연구원) · 2차 `kr.pool.ntp.org` · 3차 `time.google.com` (KST 고정)

### 2. 기상청 APIHub & Open-Meteo 날씨 지원
- **기상청 APIHub (추천)**: 국내 공식 초단기실황(`getUltraSrtNcst`) + 단기예보(`getVilageFcst`) 연동. 위도·경도를 입력하면 기상청 격자 좌표(`nx, ny`)로 자동 변환됩니다.
- **Open-Meteo (API 키 불필요)**: 키 발급 없이 좌표만으로 무료 사용 가능 (`자동` / `ECMWF 유럽모델` 선택 지원)
- **실시간 한국 지역 검색**: 웹 설정 UI에서 시·구·동·읍·면 이름으로 검색하면 위도·경도·표시명이 자동 입력됩니다. (주요 광역시 빠른 프리셋 포함, 기상청 격자 `nx, ny` 자동 변환)

### 3. 자유로운 폰트 & 색상 커스텀
- **웹 UI 내장 브라우저 폰트 변환기**: 별도 프로그램 없이 웹 설정 페이지에서 PC의 `.ttf` / `.otf` / `.woff2` 파일을 고르면 브라우저가 필요한 한글·숫자만 `.vlw`로 변환해 기기(LittleFS 2MB)로 무선 업로드합니다. *(현재 설정된 지역명 글자 자동 포함)*
- **프리셋 폰트 15종 포함 (`fonts_presets/`)**: DS-Digital Bold/Italic, Pretendard, 맑은 고딕, KoPub 돋움/바탕, 한산뜻돋움, Consolas, Bahnschrift
- **색상·밝기·화면 제어**: 6종 색상 프리셋(미드나잇 블루, 퓨어 OLED 블랙, 퓨어 화이트, 에메랄드, 앰버 레트로, 네온 퍼플 — 밝은 배경 시 아이콘·텍스트·구분선 명암 자동 보정), 개별 컬러 피커, 패널 색상 순서(BGR/RGB) 보정, 밝기(1~100%), 야간 저밝기 스케줄, 화면 0°/90°/180°/270° 회전

### 4. NAS / 서버 실시간 모니터링 (`MyHostinfo` 호환)
- [saintsc-ai/MyHostinfo](https://github.com/saintsc-ai/MyHostinfo)의 UDP `4210`/`4211` 프로토콜과 100% 호환
- **깜빡임 없는 부분 갱신(Zero-Flicker)**: 3초마다 바뀌는 CPU(`%`·`°C`), RAM, 디스크/볼륨 사용률과 게이지 바만 부드럽게 갱신
- **Docker / Proxmox 지원**: 제목줄 상태 요약(`D 51/51`, 오류 시 빨강 `!1`) 표시 및 상세 컨테이너 목록 페이지 ON/OFF 토글 지원
- **3가지 표시 모드**: `자동 전환`(NAS 켜졌을 때만 시계↔NAS 순환, 꺼지면 시계만) / `시계·날씨 전용` / `NAS 모니터 우선`
- **`server/hostinfo_serial.py` 동봉**: 시놀로지 NAS(`/volume1`~`/volume4` 용량 자동 표시, `°C` 표기) 및 일반 리눅스/Windows PC 겸용

---

## 설치 방법 (Wi-Fi OTA · 분해 없음)

최신 패치 파일은 [GitHub Releases](https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk/releases/latest) 페이지(또는 이 저장소의 `release/` 폴더)에서 내려받을 수 있습니다.

### 1. 순정 펌웨어(`SmallTV-Ultra`)에서 처음 설치할 때
1. 기기 모델 확인: 브라우저에서 `http://<시계 IP>/v.json` 접속 → `"m": "SmallTV-Ultra"` 확인
2. 업데이트 페이지 접속: `http://<시계 IP>/update` (또는 순정 Settings → Firmware update)
3. GitHub Releases에서 **`smalltv-ultra-kr.bin.gz`** *(압축판, 약 378KB)* 를 받아 파일 선택 후 **Update** 클릭  
   *(순정 펌웨어 OTA 공간 제한 때문에 첫 설치는 `.bin.gz` 사용을 권장합니다. 업데이트 중에는 절대 전원을 차단하지 마세요.)*
4. 재부팅 후 연결:
   - 기존 집 Wi-Fi에 자동 재연결되면 화면에 새 주소(`http://<시계 IP>`, `smalltv-xxxxxx.local`)가 7초간 표시됩니다.
   - 자동 연결되지 않으면 휴대폰으로 **`SmallTV-Clock`** Wi-Fi(비밀번호 없음)에 접속 → `http://192.168.4.1`에서 2.4GHz Wi-Fi를 입력하고 저장하세요.

### 2. 커스텀 펌웨어 설치 후 추후 업데이트할 때
- 시계 웹 설정(`http://<시계 IP>/`) → **화면 · Wi-Fi · OTA** 탭 맨 아래 **펌웨어 무선 업데이트** (또는 `http://<시계 IP>/update`)에서 GitHub Releases의 **`smalltv-ultra-kr.bin`** 을 바로 업로드합니다. *(저장된 Wi-Fi, 지역, API 키, 커스텀 폰트는 그대로 유지됩니다.)*

---

## 기상청 APIHub 무료 연동 방법 (선택)

API 키 없이도 Open-Meteo로 바로 동작하지만, 네이버·갤럭시 날씨에 가까운 국내 실측 온도와 예보를 원하시면 기상청 APIHub를 연결하세요.

1. [기상청 APIHub](https://apihub.kma.go.kr/) 회원가입 및 로그인
2. **예특보 > 단기예보 > 동네예보(초단기실황·초단기예보·단기예보) 조회** 메뉴에서 아래 2개 **API 활용신청**:
   - **초단기실황조회** (`getUltraSrtNcst`)
   - **단기예보조회** (`getVilageFcst`)
3. **마이페이지**에서 발급된 **`authKey`** 복사
4. 시계 웹 설정 → **날씨 · NTP** 탭 → 출처를 **`기상청 APIHub`**로 선택 → `authKey` 입력 → **날씨 설정 저장** → **지금 날씨 새로고침**

---

## NAS / 서버 모니터링 연동 방법

파이썬 3 표준 라이브러리만 사용하므로 추가 패키지 설치가 필요 없습니다.

### 시놀로지(Synology) NAS
1. SSH 접속 후 스크립트 한 줄 다운로드 및 정상 출력 확인:
   ```bash
   sudo curl -fsSL https://raw.githubusercontent.com/ttukttakttukttak/smalltv-ultra-kr-desk/main/server/hostinfo_serial.py -o /usr/local/bin/hostinfo_serial.py
   sudo chmod +x /usr/local/bin/hostinfo_serial.py
   python3 /usr/local/bin/hostinfo_serial.py --dry --once --no-usb
   ```
2. DSM **제어판 → 작업 스케줄러 → 생성 → 트리거된 작업 → 사용자 정의 스크립트**:
   - 사용자: **`root`** / 이벤트: **부팅**
   - 스크립트:
     ```bash
     /usr/bin/python3 /usr/local/bin/hostinfo_serial.py --broadcast --no-usb
     ```
3. 저장 후 해당 작업 우클릭 → **실행**

### 리눅스 · Proxmox
```bash
sudo curl -fsSL https://raw.githubusercontent.com/ttukttakttukttak/smalltv-ultra-kr-desk/main/server/hostinfo_serial.py -o /usr/local/bin/hostinfo_serial.py
sudo chmod +x /usr/local/bin/hostinfo_serial.py
sudo python3 /usr/local/bin/hostinfo_serial.py --broadcast --no-usb
```
> 재부팅 시 자동 실행하려면 `sudo crontab -e`에 아래 한 줄을 추가하세요:
> ```cron
> @reboot /usr/bin/python3 /usr/local/bin/hostinfo_serial.py --broadcast --no-usb
> ```

### Windows (PowerShell)
```powershell
Invoke-WebRequest -Uri "https://raw.githubusercontent.com/ttukttakttukttak/smalltv-ultra-kr-desk/main/server/hostinfo_serial.py" -OutFile "hostinfo_serial.py"
python .\hostinfo_serial.py --broadcast --no-usb
```

### 시계와 NAS가 연결되지 않을 때 체크
1. **서브넷이 다르거나(예: 유선 NAS + 별도 무선 AP) 자동 탐지가 안 될 때**: 시계 웹 UI → **NAS 모니터** 탭 → **직접 알림 보낼 서버 IP**에 NAS IP를 입력 후 저장하세요.
2. **방화벽**: NAS/서버 방화벽에서 **UDP `4211`** 수신을 허용하세요.

---

## 프로젝트 구조 & 직접 빌드하기

```text
├── .github/workflows/
│   └── release.yml         # GitHub Actions 자동 빌드 & Releases 배포
├── LICENSE                 # MIT License
├── platformio.ini          # PlatformIO 빌드 설정 (ESP8266 160MHz, 4MB/2MB LittleFS, ST7789)
├── include/                # 헤더 및 자동 생성 폰트/웹 UI PROGMEM 에셋
├── src/                    # 펌웨어 소스 (config, weather, nas_monitor, display_ui, web_server, main)
├── web/index.html          # 반응형 한국어 웹 설정 UI (+ 브라우저 TTF→VLW 변환기)
├── tools/
│   ├── ttf_to_vlw.py       # TTF/OTF → TFT_eSPI .vlw & PROGMEM 헤더 생성기
│   ├── pack_web.py         # web/index.html gzip 압축 → include/web_index_gz.h
│   ├── preview_screen.py   # 240×240 테마 3종 PC 미리보기 렌더러
│   └── ...                 # PlatformIO 빌드 후크 (SPIFFS 제거, release/ 자동 출력)
├── fonts_presets/          # 미리 변환된 .vlw 폰트 프리셋 15종
├── server/hostinfo_serial.py # NAS/서버 상태 전송 스크립트 (시놀로지 볼륨 지원)
└── release/                # 빌드 결과물 (smalltv-ultra-kr.bin, .bin.gz)
```

### 로컬 빌드 명령 (Python 3 + PlatformIO)
```bash
git clone https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk.git
cd smalltv-ultra-kr-desk

# 1. 폰트 재생성 (선택)
python tools/ttf_to_vlw.py --defaults

# 2. 웹 UI 수정 시 압축 헤더 갱신
python tools/pack_web.py

# 3. 펌웨어 빌드 (release/smalltv-ultra-kr.bin & .bin.gz 자동 생성)
python -m platformio run -e smalltv_ultra
```

### GitHub Releases 자동 배포
`.github/workflows/release.yml` 워크플로우가 포함되어 있어, `v*` 태그를 푸시하거나 GitHub Actions 탭에서 **Release Firmware**를 수동 실행하면 펌웨어를 자동 빌드해 **Releases**에 `smalltv-ultra-kr.bin`, `smalltv-ultra-kr.bin.gz`, `SHA256SUMS.txt`를 첨부합니다.

```bash
git tag v1.0.0
git push origin v1.0.0
```

---

## 자주 묻는 질문 (FAQ)

### Q. 지역명 일부 글자가 화면에서 `□`로 깨져 보여요
ESP8266(RAM 80KB) 환경에서 용량과 메모리를 안정적으로 유지하기 위해 기본 내장 한글 폰트에는 주요 지명·날씨·UI 문자(약 340자)만 포함되어 있습니다.  
기본 폰트에 없는 동네 이름을 입력하면 웹 설정창에 자동 안내 배너가 뜨며, 아래 3단계로 **1번만** 해결할 수 있습니다:
1. 시계 웹 설정 → **폰트 커스텀** 탭 이동
2. PC에 있는 한글 폰트 파일 선택 *(예: Windows 기준 `C:\Windows\Fonts\malgun.ttf`)* → 용도 **`한글 날짜·날씨·UI용 (18px)`** 선택 → **변환 후 시계에 업로드** 클릭 *(현재 설정된 지역명의 글자가 자동으로 포함됩니다)*
3. 위쪽 **한글 날짜 · 날씨 · UI 폰트** 드롭다운에서 방금 올린 폰트를 선택하고 **폰트 적용** 클릭

### Q. `smalltv-ultra-kr.bin`과 `.bin.gz` 중 무엇을 올려야 하나요?
- **순정 펌웨어(`Ultra-V9.0.50`)에서 처음 설치**: 순정 OTA 용량 제한(~528KB) 때문에 **`smalltv-ultra-kr.bin.gz`** (`~378KB`)를 올리세요.
- **이미 커스텀 펌웨어 사용 중 업데이트**: OTA 공간이 1.5MB로 넓어져 있으므로 **`smalltv-ultra-kr.bin`** 또는 **`.bin.gz`** 둘 다 사용할 수 있습니다.

---

## 순정 펌웨어로 되돌리기

시계 웹 설정 → **화면 · Wi-Fi · OTA** 탭 맨 아래 **펌웨어 무선 업데이트**에서 공식 저장소([GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra/tree/main/Ultra-V9.0.50))의 `FW-Smalltv-Ultra-V9.0.50.bin` 파일을 업로드하면 순정으로 복구됩니다.

---

## 참고 프로젝트 & 면책

- 하드웨어 정보 및 참고 프로젝트:
  - [GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra)
  - [Times-Z/GeekMagic-Open-Firmware](https://github.com/Times-Z/GeekMagic-Open-Firmware)
  - [wonjj6768/smalltv-ultra-korean-custom-firmware](https://github.com/wonjj6768/smalltv-ultra-korean-custom-firmware)
  - [saintsc-ai/MyHostinfo](https://github.com/saintsc-ai/MyHostinfo) (`server/hostinfo_serial.py` 원본, MIT License)
- 본 펌웨어는 비공식 커스텀 펌웨어입니다. OTA 업데이트 중 전원 차단이나 기종 불일치로 문제가 발생할 수 있으며, 설치 및 사용에 따른 책임은 사용자 본인에게 있습니다.

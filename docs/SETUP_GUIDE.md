# 연동 및 사용 가이드

기상청 APIHub 설정, NAS / 서버 모니터링 연동, 자주 묻는 질문(FAQ) 및 순정 펌웨어 복구 방법을 안내합니다.

---

## 1. 기상청 APIHub 무료 연동 방법 (선택)

API 키 없이도 Open-Meteo로 바로 동작하지만, 네이버·갤럭시 날씨에 가까운 국내 실측 온도와 예보를 원하시면 기상청 APIHub를 연결하세요.

1. [기상청 APIHub](https://apihub.kma.go.kr/) 회원가입 및 로그인
2. **예특보 > 단기예보 > 동네예보(초단기실황·초단기예보·단기예보) 조회** 메뉴에서 아래 2개 **API 활용신청**:
   - **초단기실황조회** (`getUltraSrtNcst`)
   - **단기예보조회** (`getVilageFcst`)
3. **마이페이지**에서 발급된 **`authKey`** 복사
4. 시계 웹 설정 → **날씨 · NTP** 탭 → 출처를 **`기상청 APIHub`**로 선택 → `authKey` 입력 → **날씨 설정 저장** → **지금 날씨 새로고침**

---

## 2. NAS / 서버 모니터링 연동 방법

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

## 3. 자주 묻는 질문 (FAQ)

### Q. 지역명 일부 글자가 화면에서 `□`로 깨져 보여요
ESP8266(RAM 80KB) 환경에서 용량과 메모리를 안정적으로 유지하기 위해 기본 내장 한글 폰트에는 주요 지명·날씨·UI 문자(약 340자)만 포함되어 있습니다.  
기본 폰트에 없는 동네 이름을 입력하면 웹 설정창에 자동 안내 배너가 뜨며, 아래 3단계만 **한 번** 설정하면 해결됩니다:
1. 시계 웹 설정 → **폰트 커스텀** 탭 이동
2. PC에 있는 한글 폰트 파일 선택 *(예: Windows 기준 `C:\Windows\Fonts\malgun.ttf`)* → 용도 **`한글 날짜·날씨·UI용 (18px)`** 선택 → **변환 후 시계에 업로드** 클릭 *(현재 설정된 지역명의 글자가 자동으로 포함됩니다)*
3. 위쪽 **한글 날짜 · 날씨 · UI 폰트** 드롭다운에서 방금 올린 폰트를 선택하고 **폰트 적용** 클릭

### Q. `smalltv-ultra-kr.bin`과 `.bin.gz` 중 무엇을 올려야 하나요?
- **순정 펌웨어(`Ultra-V9.0.50`)에서 처음 설치**: 순정 OTA 용량 제한(~528KB) 때문에 **`smalltv-ultra-kr.bin.gz`** (`~378KB`)를 올리세요.
- **이미 커스텀 펌웨어 사용 중 업데이트**: OTA 공간이 1.5MB로 넓어져 있으므로 **`smalltv-ultra-kr.bin`** 또는 **`.bin.gz`** 둘 다 사용할 수 있습니다.

### Q. 미리 변환된 폰트 프리셋(`fonts_presets/`)은 어떻게 쓰나요?
저장소의 `fonts_presets/` 폴더에는 DS-Digital, Pretendard, 맑은 고딕, KoPub 돋움/바탕, 한산뜻돋움 등 **15종의 `.vlw` 파일**이 들어 있습니다.  
시계 웹 설정 → **폰트 커스텀** 탭 → **이미 만들어진 .vlw 파일 직접 업로드**에서 원하는 `.vlw` 파일을 올린 뒤 위쪽 드롭다운에서 선택하고 **폰트 적용**을 누르면 됩니다.

---

## 4. 순정 펌웨어로 되돌리기

시계 웹 설정 → **화면 · Wi-Fi · OTA** 탭 맨 아래 **펌웨어 무선 업데이트**에서 공식 저장소([GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra/tree/main/Ultra-V9.0.50))의 `FW-Smalltv-Ultra-V9.0.50.bin` 파일을 업로드하면 순정으로 복구됩니다.

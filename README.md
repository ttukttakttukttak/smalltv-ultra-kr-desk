<p align="center">
  <img src="docs/social_preview.png" alt="smalltv-ultra-kr-desk" width="100%">
</p>

<p align="center">
  <a href="https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk/releases/latest">
    <img src="https://img.shields.io/github/v/release/ttukttakttukttak/smalltv-ultra-kr-desk?color=38bdf8&label=Release" alt="Latest Release">
  </a>
  <a href="https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk/actions/workflows/release.yml">
    <img src="https://img.shields.io/github/actions/workflow/status/ttukttakttukttak/smalltv-ultra-kr-desk/release.yml?label=Build" alt="Build Status">
  </a>
  <img src="https://img.shields.io/badge/ESP8266-SmallTV--Ultra-0f172a?logo=espressif&logoColor=38bdf8" alt="ESP8266 SmallTV-Ultra">
  <a href="LICENSE">
    <img src="https://img.shields.io/github/license/ttukttakttukttak/smalltv-ultra-kr-desk?color=4ade80" alt="License">
  </a>
</p>

# smalltv-ultra-kr-desk

**GeekMagic SmallTV-Ultra (ESP8266 / ESP-12F, 240×240 ST7789 IPS)** 전용 비공식 한국어 커스텀 시계 & NAS 모니터 펌웨어입니다.  
분해나 납땜 없이 **Wi-Fi OTA**만으로 설치할 수 있으며, 한국어 시계·기상청 날씨 대시보드와 실시간 **NAS / 서버 모니터링**을 함께 제공합니다.

> [!IMPORTANT]
> **지원 기기:** `SmallTV-Ultra` (ESP8266 기반, `http://<기기 IP>/v.json`에서 `"m": "SmallTV-Ultra"` 확인)  
> ⚠️ ESP32-C2(SDC2) 신판이나 ESP32 기반 모델(Pro 등)에는 올리지 마세요.

---

## 주요 기능

- **한국어 시계 & 3가지 테마 (+ 자동 순환)**: 대형 `HH:MM:SS` 균일폭 시계, 오늘 날씨 / 시간대별 4시간 예보 / 미니멀 테마, KRISS(`ntp.kriss.re.kr`) 1차 NTP, **초·날씨·NAS·백라이트 제로 플리커 부분 갱신**
- **기상청 APIHub & Open-Meteo**: 국내 공식 초단기실황·단기예보(격자 자동 변환) 또는 API 키 없는 Open-Meteo, 웹 UI 한국 지역 검색
- **브라우저 폰트 · 색상 커스텀**: `.ttf` / `.otf` / `.woff2`를 웹 UI에서 바로 `.vlw`로 변환·업로드, 프리셋 폰트 15종(`fonts_presets/`), 색상 프리셋 6종(밝은 배경 명암 자동 보정), 야간 저밝기·화면 회전·BGR/RGB 보정
- **NAS / 서버 실시간 모니터링 (`MyHostinfo` 호환)**: UDP `4210`/`4211` 호환, 시놀로지 볼륨(`/volume1`~`/volume4`)·Docker·Proxmox 지원, `server/hostinfo_serial.py` 동봉

<p align="center">
  <img src="preview_themes.png" alt="테마 3종 미리보기"><br>
  <sub>왼쪽부터 ① 오늘 날씨 시계 · ② 시간대별 4시간 예보 · ③ 미니멀 시계</sub>
</p>

---

## 빠른 설치 (Wi-Fi OTA · 분해 없음)

최신 펌웨어 파일은 [GitHub Releases](https://github.com/ttukttakttukttak/smalltv-ultra-kr-desk/releases/latest)에서 내려받을 수 있습니다.

### 1. 순정 펌웨어(`SmallTV-Ultra`)에서 처음 설치할 때
1. 브라우저에서 `http://<시계 IP>/v.json` 접속 → `"m": "SmallTV-Ultra"` 확인
2. `http://<시계 IP>/update` 접속 → Releases의 **`smalltv-ultra-kr.bin.gz`** *(약 378KB)* 업로드  
   *(업데이트 중에는 절대 전원을 차단하지 마세요.)*
3. 재부팅 후 기존 Wi-Fi에 자동 재연결되면 화면에 새 주소가 표시됩니다.  
   *(연결 실패 시 **`SmallTV-Clock`** Wi-Fi 접속 → `http://192.168.4.1`에서 2.4GHz Wi-Fi 설정)*

### 2. 커스텀 펌웨어 설치 후 추후 업데이트할 때
- 시계 웹 설정(`http://<시계 IP>/`) → **화면 · Wi-Fi · OTA** 탭 → **펌웨어 무선 업데이트**에서 Releases의 **`smalltv-ultra-kr.bin`** 을 업로드하세요. *(기존 설정과 커스텀 폰트는 유지됩니다.)*

---

## 상세 문서

| 문서 | 내용 |
|---|---|
| [연동 및 사용 가이드 (`docs/SETUP_GUIDE.md`)](docs/SETUP_GUIDE.md) | 기상청 APIHub 발급, 시놀로지/리눅스/Windows NAS 한 줄 연동, FAQ, 순정 복구 |
| [아키텍처 및 개발 가이드 (`docs/ARCHITECTURE.md`)](docs/ARCHITECTURE.md) | 하드웨어 핀맵, 구조도, 제로 플리커 설계, 메모리 최적화, Web API, 빌드·Releases 배포 |

---

## 참고 프로젝트 & 라이선스

- 참고 프로젝트:
  - [GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra)
  - [Times-Z/GeekMagic-Open-Firmware](https://github.com/Times-Z/GeekMagic-Open-Firmware)
  - [wonjj6768/smalltv-ultra-korean-custom-firmware](https://github.com/wonjj6768/smalltv-ultra-korean-custom-firmware)
  - [saintsc-ai/MyHostinfo](https://github.com/saintsc-ai/MyHostinfo) (`server/hostinfo_serial.py` 원본, MIT License)
- 라이선스: [MIT License](LICENSE)
- 본 펌웨어는 비공식 커스텀 펌웨어이며, 설치 및 사용에 따른 책임은 사용자 본인에게 있습니다.

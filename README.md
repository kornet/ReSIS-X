# ReSIS-X

**한국어** | **English**

2000년 초중반 한국 피처폰(KTF 멀티팩 등)에서 쓰이던 `.sis` 이미지 컨테이너를 디코딩하고, 투명 GIF로 보내거나 Win32 뷰어로 보는 작은 C 툴킷임.

A small C toolkit that decodes proprietary `.sis` (SAF/SIS) image containers from KTF Multipack / Korean feature phones, exports transparent GIFs, and opens them in a Win32 viewer.

---

## 기능 / Features

| | 한국어 | English |
|---|--------|---------|
| CLI | `.sis` → GIF89a 일괄 변환 | Batch `.sis` → GIF89a |
| GUI | 프레임 미리보기·재생·단일 프레임 저장 | Preview, play, save one frame |
| Imagine | 선택적 `.plg` 플러그인 (애니메이션) | Optional Imagine `.plg` (animation) |
| 팔레트 | 내장 마스터 팔레트 고정 | Always the bundled master palette |
| 의존성 | 시스템 **zlib** (`-lz`) | System **zlib** (`-lz`) |

다중 프레임 애니메이션(재생·애니메이션 GIF)은 해당 샘플 `.sis`가 없어 확인해 보지 못했음.

Multi-frame animation (playback and animated GIF) was not verified — no sample `.sis` with multiple frames was available.

---

## 요구 사항 / Requirements

- **CLI** (`resis-convert`): Windows (MinGW-w64) 또는 Linux / macOS.  
  **CLI** (`resis-convert`): Windows (MinGW-w64) or Linux / macOS.
- **GUI** (`resis-view`): **Windows만 지원** (Win32). Linux·macOS·WSL에서는 빌드되지 않음.  
  **GUI** (`resis-view`): **Windows only** (Win32). Not built on Linux, macOS, or WSL.
- **zlib** 개발 패키지 (헤더 + `libz`)  
  **zlib** development package (headers + `libz`)

### zlib 설치 / Install zlib

```bash
# MSYS2 (MINGW64)
pacman -S mingw-w64-x86_64-zlib

# Debian / Ubuntu
sudo apt install zlib1g-dev

# macOS
brew install zlib
```

zlib가 기본 경로에 없으면:

```bat
set ZLIB_CFLAGS=-IC:\path\to\zlib\include
set ZLIB_LIBS=-LC:\path\to\zlib\lib -lz
build.bat
```

```bash
make ZLIB_CFLAGS="-I/path/include" ZLIB_LIBS="-L/path/lib -lz"
```

---

## 디렉터리 구조 / Layout

```
ReSIS-X/
├── include/sis.h          # public API
├── src/                   # decoder, CLI, platform helpers, Win32 viewer
├── plugin/imagine/        # optional Imagine viewer .plg (embeds decoder)
├── samples/               # tiny .sis / .bmp fixtures
├── Makefile
├── build.bat
├── LICENSE
└── README.md
```

### Imagine 플러그인 / Imagine plugin

Windows에서 `plugin\imagine\build.bat`으로 `SIS.plg` 또는 `SIS.plg64`를 만든 뒤, Imagine의 Plugin 폴더에 복사하면 `.sis` / `.saf`를 열고 멀티프레임 애니메이션을 재생할 수 있음. ReSIS-X CLI/GUI와 별개이며 디코더를 플러그인 DLL에 정적 내장함.

On Windows, run `plugin\imagine\build.bat` to build `SIS.plg` or `SIS.plg64`, then copy it into Imagine’s Plugin folder to open `.sis` / `.saf` (including multi-frame animation). Independent of the CLI/GUI; the decoder is statically linked into the plugin DLL.
---

## 빌드 / Build

```bat
build.bat
```

또는 / or:

```bash
make
```

Windows 생성물 / Windows outputs: `resis-convert.exe`, `resis-view.exe`  
POSIX(Linux·macOS·WSL) 생성물 / POSIX outputs: `resis-convert`만 — GUI는 Windows 전용  
POSIX (Linux / macOS / WSL) outputs: `resis-convert` only — GUI is Windows-only

```bash
# Linux / macOS / WSL — CLI only (no resis-view)
sudo apt install zlib1g-dev   # Debian/Ubuntu
make
./resis-convert --file samples/walk1.sis
```

---

## 사용법 / Usage

```bat
resis-convert.exe --file samples\walk1.sis
resis-convert.exe --dir  samples
```

```bash
./resis-convert --file samples/walk1.sis
./resis-convert --dir  samples
```

```bat
rem Windows only
resis-view.exe
resis-view.exe samples\walk1.sis
```

경로는 Win32처럼 `wchar_t`로 다룸. CLI 메시지는 UTF-8(`printf` + `SetConsoleOutputCP`). GUI 문자열은 `L"..."` wide 리터럴임.  
Paths use `wchar_t` the usual Win32 way. CLI messages are UTF-8 (`printf` + `SetConsoleOutputCP`). GUI strings are `L"..."` wide literals.

---

## 동작 요약 / How it works

`.sis`는 zlib/DEFLATE 스트림을 둘로 나눠 둠:

The `.sis` format splits what would normally be one zlib/DEFLATE stream:

1. **Chunk 11** — dynamic Huffman tables  
2. **Chunk 4** — payload after a 16-bit zlib header + 3-bit block header  

디코더가 chunk 11 길이를 잰 뒤 raw DEFLATE 블록을 다시 조립하고 (`BFINAL=1`, `BTYPE=2`), `inflateInit2(..., -15)`로 품.

The decoder measures chunk 11, rebuilds a raw DEFLATE block (`BFINAL=1`, `BTYPE=2`), and inflates with `inflateInit2(..., -15)`.

팔레트는 컨테이너에 없음. 항상 내장 마스터 팔레트를 씀.

Palettes are not stored in the container. The bundled master palette is always used.

---

## 히스토리 / History

갖고 있던 옛 `.sis`를 다시 열어 보고 싶었으나, 복호화·변환 툴을 찾을 수 없었음. 그 시절 BREW 플랫폼을 PC에 내려받은 뒤, `.sis` 변환이 들어 있는 `BREW.dll`로 바꿔 끼워 가며 내용을 확인해야 했음.

I wanted to reopen old `.sis` files I’d kept, but no usable decryption or conversion tool turned up. The only path was to install the BREW platform of that era, swap in a `BREW.dll` that could convert `.sis`, and view the images there.

PC에서 직접 풀고자 zlib로 디코딩을 시도했지만 실패. `BREW.dll`의 변환 함수를 파이썬에서 FFI로 불러 복호화하던 중, DLL 안의 zlib 관련 디컴파일된 소스에서 스트림이 나뉘어 있다는 단서를 얻었고, 그 실마리를 바탕으로 이 프로그램을 썼음.

Decoding with zlib alone on the PC failed. Calling `BREW.dll`’s conversion routine through Python FFI worked; studying the zlib-related decompiled code inside that DLL revealed the split-stream layout. That insight became this toolkit.

---

## 저자 / Author

저자는 The University of Sydney에 재학 중인 K. Joo임.  
블로그: [https://blog.joomoney.net/](https://blog.joomoney.net/)

Author: K. Joo, student at The University of Sydney.  
Blog: [https://blog.joomoney.net/](https://blog.joomoney.net/)

---

## 라이선스 / License

MIT — see [LICENSE](LICENSE).  
링크하는 zlib는 [zlib License](https://www.zlib.net/zlib_license.html)임.

Linked zlib is under the [zlib License](https://www.zlib.net/zlib_license.html).

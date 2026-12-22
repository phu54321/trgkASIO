# trgkASIO

한국어 | [English](README.en.md)

trgkASIO는 Windows용 가상 ASIO 드라이버입니다. 리듬게임 같은 ASIO 프로그램의 소리를 쓰던 이어폰이나 스피커로 낮은 지연으로 내고,
같은 소리를 녹음이나 방송용 장치로도 함께 보냅니다.

- 이어폰, 스피커, USB DAC를 ASIO 장치처럼 쓰기
- 같은 소리를 여러 장치로 내서 OBS 등으로 녹음하기
- 디스코드나 브라우저 같은 다른 프로그램 소리를 ASIO 소리에 섞기

<img src="imgs/settings_sound.png" alt="trgkASIO 설정 창" width="400">

## 설치

1. [Releases](https://github.com/phu54321/trgkASIO/releases/)에서 `Setup_trgkASIO.exe`를 받습니다.
2. 실행해서 설치합니다. 관리자 권한이 필요합니다.

32비트와 64비트 ASIO 프로그램에서 모두 쓸 수 있습니다.

> [!NOTE]
> 백신이 설치 파일을 악성 코드로 잘못 진단한 [사례](https://github.com/phu54321/trgkASIO/issues/3)가 있습니다.
> Releases에는 GitHub Actions가 공개된 소스 코드로 빌드한 파일만 올립니다.
> 걱정되면 [GitHub Actions](https://github.com/phu54321/trgkASIO/actions/workflows/build.yml?query=branch%3Amaster)의 빌드 결과에서
> `trgkASIO-installer`를 직접 받으세요. GitHub에 로그인해야 받을 수 있습니다.

## 시작하기

1. ASIO 프로그램의 소리 설정에서 출력 장치로 `trgkASIO`를 고릅니다.
   게임별 화면은 [아래](#game-settings)에 있습니다.
2. 소리가 나는지 확인합니다. 처음에는 Windows 기본 출력 장치로 나옵니다.
3. 같은 화면에서 버퍼 크기를 조절합니다. 작을수록 지연이 줄지만, 너무 작으면 소리가 끊기거나 안 나옵니다.

다른 장치로 듣고 싶으면 Windows 기본 출력 장치를 바꾸고 ASIO 프로그램을 다시 켜세요.
Windows 기본 출력과 다른 장치를 쓰고 싶을 때만 설정 창에서 `메인 출력`을 직접 고르면 됩니다.

### <a id="game-settings"></a>게임별 설정 화면

#### DJMAX RESPECT V

![DJMAX RESPECT V 소리 설정](imgs/djmax_settings.png)

#### EZ2ON REBOOT : R

![EZ2ON REBOOT : R 소리 설정](imgs/ez2on_settings.png)

#### beatoraja

![beatoraja 소리 설정](imgs/beatoraja_settings.png)

### 설정 창 열기

ASIO 프로그램이 켜져 있을 때 트레이 아이콘 메뉴에서 `설정`을 누릅니다. 저장하면 출력 장치를 바로 다시 엽니다.
메인 출력과 채널 수는 ASIO 프로그램을 다시 켜야 바뀝니다.

ASIO 프로그램을 켜지 않고 설정하려면 시작 메뉴에서 `trgkASIO Configurator`를 실행하세요.

## OBS로 녹음하면서 다른 소리도 듣기

ASIO 프로그램이 메인 출력을 쓰는 동안에는 두 가지가 안 됩니다.

- 메인 출력의 소리는 Windows 믹서를 거치지 않아서 OBS로 바로 녹음할 수 없습니다.
- 디스코드나 브라우저 같은 다른 프로그램은 메인 출력으로 소리를 내지 못합니다.

설정 창에서 아래 두 곳을 설정하면 둘 다 해결됩니다. 하나만 필요하면 그 부분만 설정하세요.

<img src="imgs/settings_recording.png" alt="녹음할 장치와 다른 프로그램 소리를 설정하는 곳" width="500">

위 화면은 USB 이어폰을 Windows 기본 출력 장치로 쓸 때의 예입니다. `메인 출력`이 `Windows 기본 출력 장치`라서 ASIO 소리는 USB 이어폰으로 나옵니다.
여기에 안 쓰는 내장 스피커를 활용해서 OBS 녹음을 하고, 다른 프로그램 소리는 [VB-CABLE](https://vb-audio.com/Cable/)로 받습니다.

1번과 2번에는 메인 출력이 아닌 장치를 고르고, 서로 다른 장치를 써야 합니다.

### <a id="obs-recording"></a>1. OBS로 녹음하기

1. `같은 소리를 함께 낼 장치` 옆의 `추가`를 누르고 안 쓰는 스피커를 고릅니다.
2. `시작 시 음소거 (OBS 녹음용 출력)`를 켭니다. 스피커로는 소리가 안 나지만 OBS에는 녹음됩니다.
3. OBS에 `오디오 출력 캡처`(Audio Output Capture) 소스를 추가하고 같은 스피커를 고릅니다.

   <img src="imgs/obs_settings.png" alt="OBS 오디오 출력 캡처에서 스피커를 고른 화면" width="500">

녹음에는 ASIO 소리와 2번에서 섞은 다른 프로그램 소리가 함께 들어갑니다.
2번도 쓴다면 OBS의 `데스크톱 오디오`는 끄세요. 켜 두면 다른 프로그램 소리가 두 번 녹음될 수 있습니다.

안 쓰는 스피커가 없으면 VB-CABLE의 `CABLE Input`을 추가하고, 녹음 프로그램에서 마이크(입력 장치)로 `CABLE Output`을 고르세요.
이때 2번에는 `CABLE Input`이 아닌 다른 장치가 필요합니다.

### <a id="other-programs"></a>2. 다른 프로그램 소리 함께 듣기

1. `다른 프로그램 소리도 함께 내기`를 켭니다.
2. 바로 아래에서 `CABLE Input`을 고릅니다. 1번에서 쓰지 않는 다른 스피커도 됩니다.
3. `ASIO를 쓰는 동안 Windows 기본 출력을 이 장치로 바꾸기`를 켭니다.
4. 다른 프로그램 소리가 너무 크면 `섞을 볼륨`을 줄입니다.

ASIO 프로그램을 끄면 Windows 기본 출력은 원래대로 돌아옵니다.
출력 장치를 따로 지정해 둔 프로그램은 자동으로 바뀌지 않으니, 그 프로그램의 출력 장치를 `기본값`으로 바꾸세요.

## 문제 해결

| 증상 | 해 볼 것 |
| --- | --- |
| 소리가 끊기거나 이상함 | [출력 리셋](#output-reset)을 합니다. 자주 그러면 버퍼 크기를 키웁니다. |
| 소리가 아예 안 남 | 버퍼 크기를 키우거나 `메인 출력 연결 방식`을 바꿔 봅니다. |
| 처음에 잠깐 나오고 멈춤 | 쓰는 ASIO 프로그램 이름과 함께 [이슈](https://github.com/phu54321/trgkASIO/issues)를 남겨 주세요. |
| 녹음에 소리가 없음 | `같은 소리를 함께 낼 장치`에 녹음용 장치가 있는지, [OBS에서 같은 장치를 골랐는지](#obs-recording) 확인합니다. |
| 다른 프로그램 소리가 안 남 | [다른 프로그램 소리 함께 듣기](#other-programs)대로 설정합니다. |

### <a id="output-reset"></a>출력 리셋

소리가 끊기거나 이상해졌을 때 ASIO 프로그램을 끄지 않고 출력 장치만 다시 엽니다. 소리가 잠깐 멈췄다가 돌아옵니다.

- **트레이 메뉴**: 트레이 아이콘 메뉴에서 `출력 리셋 (장치 다시 열기)`을 누릅니다.
- **단축키**: 설정 창의 `리셋 단축키` 칸을 누르고 원하는 키를 누른 뒤 저장합니다. 게임 화면에서 나가지 않고 리셋할 수 있어서 지정해 두면 편합니다.
  처음에는 지정된 키가 없습니다.

### 장치 호환성

- 제조사가 ASIO 드라이버를 제공하는 장비라면 그 드라이버를 쓰는 것을 추천합니다.
- 호환성은 주로 USB DAC(예: 애플 USB-C - 3.5mm 어댑터)로 테스트했습니다.
- 내장 사운드카드는 지연이 충분히 낮아지지 않는 경우가 많을 것으로 예상합니다. Realtek Audio에서는 실제로 그랬습니다.

잘 안 되는 장치가 있으면 [이슈](https://github.com/phu54321/trgkASIO/issues)로 알려 주세요.

## 버그 제보

1. 설정 창 고급 탭에서 `로그 수준`을 `trace`로 바꿉니다.
2. ASIO 프로그램을 다시 켜고 문제를 재현합니다.
3. 고급 탭의 `로그 폴더 열기`를 눌러 `trgkASIO.log`를 찾습니다.
4. [이슈](https://github.com/phu54321/trgkASIO/issues)에 로그 파일을 첨부하고, 쓰는 장치와 ASIO 프로그램 이름을 적어 주세요.

이슈는 편하게 남겨 주세요 :) 다만 취미 프로젝트라서 언제 고쳐질지는 기대하지 말아 주세요.

## 더 자세한 설정

설정 파일의 모든 항목과 메인 출력 연결 방식, 로그 파일은 [docs/settings.md](docs/settings.md)에 정리했습니다.

## 빌드

서브모듈까지 받은 뒤 CMake로 빌드합니다. Visual Studio Community 2022에서만 테스트했습니다.

```bat
git clone --recursive https://github.com/phu54321/trgkASIO.git
cd trgkASIO
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --target BuildAll
```

설치 파일까지 만드는 과정은 [build.yml](.github/workflows/build.yml)을 참고하세요.

## 코드 라이선스 (License)

> NOTE: The license below only applies to the source code of TrgkASIO itself. the
> ASIO trademark and ASIO SDK are subject to specific license terms; see
> "Steinberg ASIO Licensing Agreement" in the ASIO SDK.
>
> ASIO is a trademark and software of Steinberg Media Technologies GmbH.


다음 오픈소스 프로젝트 코드를 참조했습니다.

- ASIO2WASAPI: https://github.com/levmin/ASIO2WASAPI
- FlexASIO: https://github.com/dechamps/FlexASIO/
- PortAudio: http://www.portaudio.com/

메인 라이선스는 [GPL 3.0](./LICENSE.txt) 를 따릅니다.

## 감사의 말 (Acknowledgements)

- [ASIO4ALL](https://asio4all.org/) (Michael Tippach): WASAPI를 거치지 않고 WDM-KS로 장치에 직접 출력해
  지연을 줄인다는 아이디어를 얻었습니다. ASIO4ALL의 코드는 들어 있지 않습니다.

  The idea of lowering latency by sending audio straight to the device through WDM-KS comes from ASIO4ALL.
  trgkASIO contains no ASIO4ALL code.

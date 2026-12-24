# trgkASIO

한국어 | [English](README.en.md)

trgkASIO는 Windows용 가상 ASIO 드라이버입니다. 리듬 게임처럼 ASIO를 지원하는 프로그램에서
평소 쓰던 이어폰이나 스피커로 소리를 들을 때 지연을 줄여 줍니다.

- 이어폰, 스피커, USB DAC를 ASIO 장치처럼 쓸 수 있습니다.
- 같은 소리를 여러 장치로 동시에 보내 OBS로 녹음하거나 방송할 수 있습니다.
- 게임 소리와 함께 디스코드 음성 채팅이나 브라우저 소리도 들을 수 있습니다.

<img src="imgs/settings_sound.png" alt="trgkASIO 설정 창" width="400">

## 설치

1. [Releases](https://github.com/phu54321/trgkASIO/releases/)에서 `Setup_trgkASIO.exe`를 받습니다.
2. 내려받은 파일을 실행해 설치합니다. 설치하려면 관리자 권한이 필요합니다.

> [!NOTE]
> 백신이 설치 파일을 악성 코드로 [오진한 적이 있습니다](https://github.com/phu54321/trgkASIO/issues/3).
> Releases에는 공개 소스 코드를 GitHub Actions로 빌드한 파일만 올립니다.
> 설치 파일을 직접 받아 확인하고 싶다면 GitHub에 로그인한 뒤
> [GitHub Actions](https://github.com/phu54321/trgkASIO/actions/workflows/build.yml?query=branch%3Amaster) 빌드 결과에서 `trgkASIO-installer`를 받으세요.

## 시작하기

1. 게임이나 프로그램의 소리 설정에서 출력 장치로 `trgkASIO`를 선택합니다. [게임별 설정 화면](#game-settings)을 참고하세요.
2. Windows 기본 출력 장치에서 소리가 나는지 확인합니다.
3. 같은 화면에서 버퍼 크기를 조절합니다. 버퍼가 작을수록 지연이 줄어들지만, 너무 작으면 소리가 끊기거나 아예 나지 않을 수 있습니다.

재생 중에 작업 표시줄의 trgkASIO 트레이 아이콘에 마우스를 올리면 샘플 레이트, 버퍼 크기, 메인 출력의 지연을 확인할 수 있습니다.

<img src="imgs/tray_tooltip.png" alt="트레이 툴팁에 표시된 샘플 레이트, 버퍼 크기와 출력 지연" width="368">

실행 중에 출력 장치를 바꾸려면 trgkASIO 설정 창의 `메인 출력`에서 장치를 선택하고 저장하세요.
`Windows 기본 출력 장치`는 ASIO 프로그램을 시작할 때의 기본 장치를 가리킵니다.

### <a id="game-settings"></a>게임별 설정 화면

#### DJMAX RESPECT V

![DJMAX RESPECT V 소리 설정](imgs/djmax_settings.png)

#### EZ2ON REBOOT : R

![EZ2ON REBOOT : R 소리 설정](imgs/ez2on_settings.png)

#### beatoraja

![beatoraja 소리 설정](imgs/beatoraja_settings.png)

### 설정 창 열기

ASIO 프로그램을 실행 중이라면 작업 표시줄의 trgkASIO 트레이 아이콘 메뉴에서 `설정 / Settings`를 선택하세요.
ASIO 프로그램을 실행하지 않고도 시작 메뉴에서 `trgkASIO Configurator`를 열어 설정을 바꿀 수 있습니다.

<img src="imgs/tray_menu.png" alt="설정, 로그 보기, 출력 리셋이 있는 trgkASIO 트레이 메뉴" width="290">

설정 창과 트레이 메뉴는 한국어, 영어, 일본어를 지원합니다.
탭 위의 `언어 / Language`에서 언어를 선택하고 `확인`을 누른 뒤 설정 창을 다시 열면 적용됩니다.

설정을 저장하면 trgkASIO가 출력 장치를 바로 다시 엽니다.
채널 수를 바꾼 경우에만 ASIO 프로그램을 다시 실행해야 합니다.

`메인 출력 연결 방식`을 바꾸려면 먼저 `메인 출력` 목록에서 해당 장치를 직접 선택하세요.
연결 방식은 장치별로 저장되므로, 변경한 뒤 `Windows 기본 출력 장치`로 돌아가서 저장해도 됩니다.

## OBS로 녹음하면서 다른 프로그램 소리도 듣기

ASIO 프로그램이 메인 출력 장치를 사용하는 동안에는 다음과 같은 제약이 있습니다.

- ASIO 소리는 Windows 믹서를 거치지 않으므로 OBS에서 메인 출력 장치를 직접 녹음할 수 없습니다.
- 디스코드나 브라우저 등 다른 프로그램은 같은 장치로 소리를 재생할 수 없습니다.

OBS로 녹음하려면 아래 화면의 1번을, 다른 프로그램 소리도 들으려면 2번을 설정하세요.
어느 쪽이든 메인 출력과 다른 장치를 선택하세요. 두 기능을 함께 쓸 때는 1번과 2번에도 서로 다른 장치를 지정해야 합니다.

<img src="imgs/settings_recording.png" alt="OBS 녹음용 장치와 다른 프로그램의 소리를 받을 장치 설정" width="500">

위 예시에서는 Windows 기본 출력 장치가 USB 이어폰입니다. `메인 출력`을 `Windows 기본 출력 장치`로 두면 ASIO 소리가 USB 이어폰으로 나옵니다.
OBS 녹음용으로는 평소 쓰지 않는 내장 스피커를 사용하고, 다른 프로그램의 소리는 [VB-CABLE](https://vb-audio.com/Cable/)로 받습니다.

### <a id="obs-recording"></a>1. OBS로 녹음하기

1. `추가 출력 장치` 옆의 `추가`를 누르고 사용하지 않는 스피커를 선택합니다.
2. `시작 시 음소거 (OBS 녹음용)`를 켭니다. 이렇게 하면 스피커에서 소리가 나지 않아도 OBS로 녹음할 수 있습니다.

   <img src="imgs/settings_mute.png" alt="장치 선택 창에서 시작 시 음소거를 켠 모습" width="380">

3. OBS에서 `오디오 출력 캡처`(Audio Output Capture) 소스를 추가하고 앞서 선택한 스피커를 지정합니다.

   <img src="imgs/obs_settings.png" alt="OBS 오디오 출력 캡처에서 스피커를 고른 화면" width="500">

[다른 프로그램 소리 함께 듣기](#other-programs)도 설정하면 ASIO 소리와 다른 프로그램 소리가 함께 녹음됩니다.
이때는 다른 프로그램 소리가 두 번 녹음되지 않도록 OBS의 `데스크톱 오디오`를 끄세요.

여분의 스피커가 없다면 스피커 대신 VB-CABLE의 `CABLE Input`을 추가하고, 녹음 프로그램에서 마이크(입력 장치)로 `CABLE Output`을 선택하세요.
이 경우 아래 2번에서는 `CABLE Input` 대신 다른 장치를 사용해야 합니다.

### <a id="other-programs"></a>2. 다른 프로그램 소리 함께 듣기

1. `다른 프로그램 소리 함께 듣기`를 켭니다.
2. 바로 아래에서 `CABLE Input`을 선택합니다. 메인 출력이나 OBS 녹음에 쓰지 않는 스피커를 선택해도 됩니다.
3. `ASIO 사용 중 이 장치를 Windows 기본 출력으로 설정`을 켭니다.
4. 다른 프로그램 소리가 너무 크면 `다른 프로그램 볼륨`을 줄입니다.

ASIO 프로그램을 종료하면 Windows 기본 출력 장치는 원래대로 돌아옵니다.
출력 장치를 따로 지정해 둔 프로그램은 Windows 기본 설정을 따르지 않습니다. 해당 프로그램의 출력 장치를 `기본값`으로 바꿔 주세요.

## 문제 해결

| 증상 | 해결 방법 |
| --- | --- |
| 소리가 끊기거나 이상하게 들림 | [출력 리셋](#output-reset)을 해 보세요. 문제가 반복되면 버퍼 크기를 키워 보세요. |
| 소리가 전혀 나지 않음 | 버퍼 크기를 키우거나 `메인 출력 연결 방식`을 바꿔 보세요. |
| 처음에만 소리가 잠깐 나다가 멈춤 | 사용 중인 ASIO 프로그램 이름과 함께 [이슈](https://github.com/phu54321/trgkASIO/issues)를 남겨 주세요. |
| 소리가 녹음되지 않음 | `추가 출력 장치`에 녹음용 장치를 추가했는지, [OBS에서도 같은 장치를 선택했는지](#obs-recording) 확인하세요. |
| 다른 프로그램 소리가 들리지 않음 | [다른 프로그램 소리 함께 듣기](#other-programs)를 참고해 설정하세요. |

### <a id="output-reset"></a>출력 리셋

소리가 끊기거나 이상하게 들리면 ASIO 프로그램을 종료하지 않고 출력 장치만 다시 열 수 있습니다.
이때 소리가 잠시 멈췄다가 다시 나옵니다.

- **트레이 메뉴에서** `출력 리셋 (장치 다시 열기)`을 선택하세요.
- **단축키를 쓰려면** 설정 창에서 `출력 리셋 단축키` 칸을 클릭하고 원하는 키를 누른 뒤 저장하세요.
  기본 단축키는 없습니다. 미리 지정해 두면 게임 화면을 벗어나지 않고도 출력을 리셋할 수 있습니다.

### 장치 호환성

- 장치 제조사에서 ASIO 드라이버를 제공한다면 해당 드라이버를 권장합니다.
- 호환성 테스트는 애플 USB-C - 3.5mm 어댑터 같은 USB DAC를 중심으로 진행했습니다.
- 내장 사운드 카드에서는 지연이 충분히 줄어들지 않을 수 있습니다. Realtek Audio를 테스트했을 때도 그랬습니다.

사용 중인 장치에서 문제가 생기면 [이슈](https://github.com/phu54321/trgkASIO/issues)로 알려 주세요.

## 버그 제보

1. 설정 창의 고급 탭에서 `로그 수준`을 `trace`로 바꿉니다.
2. ASIO 프로그램을 다시 실행하고 문제를 재현합니다.
3. 고급 탭에서 `로그 폴더 열기`를 눌러 `trgkASIO.log`를 찾습니다.
4. [이슈](https://github.com/phu54321/trgkASIO/issues)에 로그 파일을 첨부하고 사용 중인 장치와 ASIO 프로그램의 이름을 적어 주세요.

이슈는 언제든 편하게 남겨 주세요 :) 취미로 개발하는 프로젝트라 수정 시점을 미리 약속드리기는 어렵습니다.

## 더 자세한 설정

[설정 파일 문서(영어)](docs/settings.md)에서 설정 파일의 각 항목과 메인 출력 연결 방식, 로그 파일에 대해 자세히 설명합니다.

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


다음 오픈소스 프로젝트의 코드를 참고했습니다.

- ASIO2WASAPI: https://github.com/levmin/ASIO2WASAPI
- FlexASIO: https://github.com/dechamps/FlexASIO/
- PortAudio: http://www.portaudio.com/

trgkASIO의 소스 코드에는 [GPL 3.0](./LICENSE.txt)을 적용합니다.

## 감사의 말 (Acknowledgements)

- [ASIO4ALL](https://asio4all.org/) (Michael Tippach): WASAPI를 거치지 않고 WDM-KS로 소리를 장치에 직접 보내
  지연을 줄이는 아이디어를 얻었습니다. trgkASIO에는 ASIO4ALL 코드가 포함되어 있지 않습니다.

  The idea of lowering latency by sending audio straight to the device through WDM-KS comes from ASIO4ALL.
  trgkASIO contains no ASIO4ALL code.

# trgkASIO

trgkASIO는 가상 ASIO를 쉽게 만들어주는 프로그램입니다. 가상ASIO를 사용하면서 [VB-Audio Virtual Audio Cable](https://vb-audio.com/Cable/) 같은
프로그램을 활용해 소리를 OBS/반디캠 등으로 녹음할 수 있습니다.

## 설치방법

[Releases](https://github.com/phu54321/TrgkASIO/releases/) 폴더에서 가장 최근 릴리즈를 다운받아서 `Install.exe` 를 관리자 권한으로 실행하면 설치가
끝납니다.

추가적으로 ASIO를 녹음하려면 [VB-Audio 사이트](https://vb-audio.com/Cable/)로 가서 Virtual Audio Cable을 설치하시면 됩니다.

## 사용방법 (공통)

소리는 2곳으로 나갑니다.

- 기본 오디오 장치: 지금 아무 유튜브나 틀었을 때 이어폰으로 나오면 그 이어폰으로, 스피커로 나오면 그 스피커로
- VB-Audio Virtual Audio Cable: OBS나 반디캠 녹화용으로 쓰세요.

자세한 설정은 밑에 `설정` 파트 참고하세요. 일반인은 딱히 건드릴 필요 없을겁니다.

ASIO 프로그램이 버퍼를 채울 때마다 `ASIOOutputReady` 를 호출해야 합니다. 호출하지 않는 프로그램은 지원하지 않으며,
이런 프로그램에서는 소리가 처음에 잠깐 나오고 멈춥니다.

## 장치 호환성

첫 번째 출력 장치(메인 출력)에 따라 잘 되는 정도가 다릅니다.

| 장치 | 상태 |
| --- | --- |
| USB Audio Class 1 장치 (대부분의 USB 이어폰, 헤드폰, DAC) | 잘 되는 것으로 보입니다 |
| USB Audio Class 2 장치 | 아직 확인하지 못했습니다 |
| 메인보드 내장 사운드카드 | 잘 안 됩니다 |
| 제조사 드라이버를 따로 설치해야 하는 장치 | 잘 안 됩니다 |

USB 장치가 어느 쪽인지는 장치 관리자에서 그 장치의 드라이버 파일로 알 수 있습니다.
`usbaudio.sys` 면 Audio Class 1, `usbaudio2.sys` 면 Audio Class 2입니다.

## 소리가 끊길 때

ASIO 프로그램을 끄지 않고 출력 장치만 다시 열 수 있습니다.

- 트레이 아이콘 메뉴에서 `출력 리셋 (장치 다시 열기)` 를 누르세요.
- 설정 창의 `리셋 단축키` 에 단축키를 지정해 두면 그 키로도 됩니다. 기본값은 없습니다.
  입력칸에서 Backspace나 Delete를 누르면 지워집니다.

리셋할 때 설정 파일을 다시 읽기 때문에, 설정 창에서 바꾼 두 번째 이후 출력 장치 목록도 반영됩니다.
첫 번째 출력 장치(메인 출력)와 채널 수는 ASIO 프로그램을 다시 켜야 반영됩니다.

## 사용방법 (DJMAX)

![DJMAX 설정화면](imgs/djmax_settings.png)

위와 같이 재생 장치를 `trgkASIO` 로 설정하면 됩니다. `오디오 버퍼 사이즈 설정` 은 원하시는 대로 하세요.

## 사용방법 (EZ2ON)

![EZ2ON 설정화면](imgs/ez2on_settings.png)

위와 같이 사운드 출력 장치를 `ASIO: trgkASIO` 로 해두시면 됩니다. `사운드 버퍼` 는 원하시는대로 낮추세요.

## 전문가 설정

- 로그는 `%LOCALAPPDATA%\trgksoft\trgkASIO\trgkASIO.log` 에 적힙니다. ASIO 프로그램을 켤 때마다 새로 쓰고,
  이전 로그는 `trgkASIO.1.log`, `trgkASIO.2.log` 순서로 남습니다. 번호가 클수록 오래된 로그입니다.
  트레이 아이콘 메뉴의 `로그 보기` 로 현재 로그를, 설정 창 고급 탭의 `로그 폴더 열기` 로 폴더를 열 수 있습니다.
- 프로그램 설정은 `C:\Users\[사용자 이름]\trgkASIO.json` 으로 할 수 있습니다.

설정 파일은 이렇게 쓰면 됩니다.

```json
{
  "logLevel": "trace",
  "deviceId": [
    "(default device)",
    "MyAudioDevice",
    "{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}"
  ],
  "sampleRate": 48000,
  "channelCount": 2,
  "bufferSize": 1024,
  "resetHotkey": "Ctrl+Alt+R",
  "language": "auto",
  "outputBackend": {
    "{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}": "wasapi"
  }
}
```

- `bufferSize`: 일단 지금은 아무 의미 없습니다.
- `logLevel`: `"trace" | "debug" | "info" | "warn" | "error"`. Trace를 하면 좀 많이 나옵니다. 기본값은 `"info"`.
- `oldLogCount`: 남길 이전 로그 수. 0에서 99 사이이고, 기본값은 5입니다.
- `deviceId`: 출력 디바이스 이름 배열. `(default device)` 는 그 시점의 Windows 기본 출력 디바이스를 뜻합니다.
  `ASIO를 쓰는 동안 Windows 기본 출력을 이 장치로 바꾸기` 가 켜져 있으면 루프백 장치로 바꾸기 전의 기본 출력 디바이스를 뜻합니다.
  첫 번째 디바이스는 드라이버가 켜질 때 정해지고, 출력 리셋을 해도 같은 디바이스를 그대로 씁니다.
- `mutedOutputs`: 두 번째 이후 출력 중 재생하는 동안 음소거할 장치. `deviceId` 에 쓴 이름이나 ID를 그대로 씁니다.
  스피커로는 소리가 안 나지만 OBS의 `오디오 출력 캡처` 로는 녹음됩니다. 그 장치로 나가는 다른 프로그램 소리도 함께 음소거됩니다.
- `loopbackInputDevice`: 다른 프로그램 소리를 가져올 장치. 메인 출력과 같은 장치면 쓰지 않습니다. 비워두면 가져오지 않습니다.
- `loopbackVolume`: 가져온 소리를 섞을 볼륨(%). 0에서 100 사이이고, 기본값은 100입니다.
- `resetHotkey`: 출력 리셋 단축키. `Ctrl`, `Alt`, `Shift`, `Win` 과 키 이름을 `+` 로 잇습니다. 비워두면 단축키를 쓰지 않습니다.
- `language`: 설정 창과 트레이 메뉴의 언어. `"auto" | "ko" | "en"`. 기본값 `"auto"` 는 Windows 표시 언어를 따릅니다.
- `outputBackend`: 디바이스별로 메인 출력(첫 번째 디바이스)을 여는 방식입니다. 메인 출력은 ASIO 버퍼 크기를 그대로 장치의
  버퍼 주기로 쓰고, 장치가 ASIO 프로그램의 콜백 시점을 정합니다.
  - 지정하지 않으면 WaveRT, WASAPI exclusive, KS 스트리밍 순서로 열리는 것을 씁니다.
  - `"wdmks"`: WaveRT, KS 스트리밍 순서로만 시도합니다.
  - `"wasapi"`: WASAPI exclusive만 시도합니다. ASIO 버퍼가 장치의 최소 주기(보통 3ms)보다 짧으면 열리지 않습니다.
  - 모두 실패하면 메인 출력 없이 알림이 뜹니다.
  두 번째 이후 디바이스는 항상 WASAPI shared 모드로 나갑니다.

## 버그 제보

- `logLevel`을 `trace` 로 설정해두고
- 문제를 재현한 뒤 `%LOCALAPPDATA%\trgksoft\trgkASIO\trgkASIO.log` 파일을 뽑으신 뒤에
- 해당 파일 첨부해서 issues 에 열어주세요

I'm okay with English, so feel free to leave issues even if you don't know Korean.
:) Nevertheless don't expect ETA: this is a hobby project.

----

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

# 설정 파일

설정은 `C:\Users\[사용자 이름]\trgkASIO.json`에 저장됩니다. 모든 항목은 설정 창에서도 바꿀 수 있으니, 직접 고칠 일은 거의 없습니다.
파일이 없으면 기본값을 씁니다. JSON 문법이 틀리면 설정을 읽지 못합니다.

```json
{
  "language": "auto",
  "deviceId": [
    "(default device)",
    "CABLE Input (VB-Audio Virtual Cable)",
    { "name": "스피커(Realtek(R) Audio)", "muted": true }
  ],
  "outputBackendOverride": {
    "{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}": "wasapi"
  },
  "channelCount": 2,
  "loopback": {
    "inputDevice": "",
    "redirectDefaultOutput": false,
    "volume": 100
  },
  "resetHotkey": "Ctrl+Alt+R",
  "logLevel": "info",
  "oldLogCount": 5
}
```

장치는 Windows에 보이는 이름이나 장치 ID로 적습니다. 정확한 이름과 ID는 로그의 `Device #` 줄에서 볼 수 있습니다.

## 출력

| 항목 | 기본값 | 설명 |
| --- | --- | --- |
| `deviceId` | `["(default device)"]` | 출력 장치 목록. 첫 번째가 메인 출력이고, 나머지는 같은 소리를 함께 낼 장치입니다. 장치마다 이름만 적거나 `{ "name": 이름, "muted": true }`로 적습니다. |
| `outputBackendOverride` | `{}` | 장치별 [메인 출력 연결 방식](#main-output-connection). `"wasapi"` 또는 `"wdmks"`입니다. |
| `channelCount` | `2` | 채널 수. 1에서 8 사이입니다. |

시작할 때 메인 출력 장치를 찾지 못하면 드라이버 초기화가 중단됩니다. 함께 낼 장치가 메인 출력을 대신하지 않습니다.
장치를 연결하거나 시작 메뉴에서 `trgkASIO Configurator`를 열어 메인 출력을 바꿔 주세요.

`(default device)`는 Windows 기본 출력 장치입니다. `loopback.redirectDefaultOutput`이 켜져 있으면 바꾸기 전의 기본 출력 장치를 뜻합니다.

### <a id="mute-on-start"></a>시작 시 음소거

`deviceId`의 `muted`는 설정 창에서 함께 낼 장치를 추가하거나 변경할 때 나오는 `시작 시 음소거 (OBS 녹음용 출력)`입니다.
적지 않으면 음소거하지 않습니다. 메인 출력에는 적용되지 않습니다.
함께 낼 장치는 녹음용으로도, 직접 듣는 용도로도 쓸 수 있어서 장치마다 고르게 되어 있습니다.

- **켜기**: 녹음에만 쓰는 스피커일 때. 스피커로는 소리가 안 나지만 OBS의 `오디오 출력 캡처`로는 녹음됩니다.
- **끄기**: 그 장치로도 소리를 들을 때. 예를 들어 이어폰과 스피커로 함께 들을 때입니다. 이때도 OBS로 녹음할 수 있습니다.

켜 두면 ASIO를 쓰는 동안 그 장치로 나가는 다른 프로그램 소리도 함께 음소거되고, 끝나면 원래대로 돌아옵니다.

## 다른 프로그램 소리

아래 항목은 `loopback` 객체 안에 적습니다.

| 항목 | 기본값 | 설명 |
| --- | --- | --- |
| `inputDevice` | `""` | 다른 프로그램 소리를 가져올 장치. 비워두면 가져오지 않습니다. 메인 출력과 같은 장치는 쓸 수 없습니다. |
| `redirectDefaultOutput` | `false` | ASIO를 쓰는 동안 Windows 기본 출력을 `inputDevice`로 바꿉니다. 그동안 그 장치는 음소거됩니다. |
| `volume` | `100` | 가져온 소리를 섞을 볼륨(%). 0에서 100 사이입니다. |

기존 파일에 `loopback`이 없으면 최상위의 `loopbackInputDevice`, `autoChangeOutputToLoopback`, `loopbackVolume`을 읽습니다.
`loopback`이 있으면 그 안의 설정만 쓰고 생략된 항목에는 기본값을 적용합니다. 설정 창에서 저장하면 새 형식으로만 기록합니다.

## 기타

<img src="../imgs/settings_advanced.png" alt="설정 창 고급 탭" width="400">

| 항목 | 기본값 | 설명 |
| --- | --- | --- |
| `resetHotkey` | `""` | 출력 리셋 단축키. `Ctrl`, `Alt`, `Shift`, `Win`과 키 이름을 `+`로 잇습니다. 비워두면 쓰지 않습니다. |
| `language` | `"auto"` | 설정 창과 트레이 메뉴의 언어. `"auto"`, `"ko"`, `"en"` 중 하나이고, `"auto"`는 Windows 표시 언어를 따릅니다. |
| `logLevel` | `"info"` | `"trace"`, `"debug"`, `"info"`, `"warn"`, `"error"` 중 하나. `trace`와 `debug`는 로그가 아주 커질 수 있습니다. |
| `oldLogCount` | `5` | 남길 이전 로그 수. 0에서 99 사이입니다. |

## 설정이 적용되는 때

출력 리셋을 하면 설정 파일을 다시 읽습니다. 트레이 메뉴로 연 설정 창에서 저장하면 자동으로 리셋합니다.
다만 메인 출력 장치와 `channelCount`는 ASIO 프로그램을 다시 켜야 바뀝니다.

## <a id="main-output-connection"></a>메인 출력 연결 방식

메인 출력은 ASIO 버퍼 크기를 그대로 장치의 버퍼 주기로 쓰고, 장치가 ASIO 프로그램의 콜백 시점을 정합니다.

| 설정 창 | `outputBackendOverride` | 시도하는 순서 |
| --- | --- | --- |
| 자동 (권장) | 지정 안 함 | WaveRT, WASAPI 독점, KS 스트리밍 |
| WASAPI 독점 | `"wasapi"` | WASAPI 독점 |
| WDM-KS (실험적) | `"wdmks"` | WaveRT, KS 스트리밍 |

- WASAPI 독점은 ASIO 버퍼가 장치의 최소 주기(보통 3ms)보다 짧으면 열리지 않습니다.
- 모두 실패하면 메인 출력 없이 동작하고 알림이 뜹니다.
- 두 번째 이후 출력은 항상 WASAPI 공유 모드를 씁니다. 그래서 메인 출력보다 조금 늦게 나옵니다.

## 로그 파일

로그는 `%LOCALAPPDATA%\trgksoft\trgkASIO\trgkASIO.log`에 적힙니다. ASIO 프로그램을 켤 때마다 새로 쓰고,
이전 로그는 `trgkASIO.1.log`, `trgkASIO.2.log` 순서로 남습니다. 번호가 클수록 오래된 로그입니다.

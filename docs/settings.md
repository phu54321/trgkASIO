# Settings file

trgkASIO stores its settings in `%USERPROFILE%\trgkASIO.json`. You can also change every setting in the preferences window.
If the file is missing, trgkASIO uses the defaults. If the JSON is invalid, trgkASIO cannot load the file.

## Example

```json
{
  "language": "auto",
  "deviceId": [
    "(default device)",
    "CABLE Input (VB-Audio Virtual Cable)",
    { "name": "Speakers (Realtek(R) Audio)", "muted": true }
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

Use the device name shown in Windows or the device ID. The `Device #` lines in the [log file](#log-files) list both.
Use the ID to distinguish devices that share a name.

## Outputs

| Key | Default | Description |
| --- | --- | --- |
| `deviceId` | `["(default device)"]` | Ordered list of output devices. The first entry is the main output. The remaining devices play the same mix. Each entry can be a string or an object such as `{ "name": "Speakers", "muted": true }`. |
| `outputBackendOverride` | `{}` | Maps each device name or ID to a [main output connection](#main-output-connection). Valid values are `"wasapi"` and `"wdmks"`. Omit the entry for automatic selection. |
| `channelCount` | `2` | Number of ASIO output channels, from 1 to 8. |

If the main output is missing at startup, driver initialization fails. Extra outputs never take its place.
Connect the device or open `trgkASIO Configurator` from the Start menu and choose another main output.

`(default device)` refers to the Windows default output. When `loopback.redirectDefaultOutput` is enabled,
it refers to the default output in use before redirection.

### Mute on start

The `muted` field corresponds to **Mute on startup (for OBS recording)** when you add or edit an extra output.
It defaults to `false`. The main output ignores this field.

- **Recording only** — Set `muted` to `true` to silence the speakers while OBS records them through **Audio Output Capture**.
- **Listening and recording** — Leave `muted` off to hear the mix on that device as well. For example, you can listen on both headphones and speakers while recording in OBS.

Muting a device also silences other programs playing through it. When the output closes, trgkASIO restores the previous mute state.

## Loopback

The `loopback` object controls how trgkASIO mixes audio from other programs into the ASIO output.

| Key | Default | Description |
| --- | --- | --- |
| `inputDevice` | `""` | Playback device to capture. An empty string disables loopback. Choose a device distinct from the main and extra outputs to avoid feedback. |
| `redirectDefaultOutput` | `false` | Temporarily makes `inputDevice` the Windows default output and mutes it while redirection is active. |
| `volume` | `100` | Volume of the captured audio in the mix, from 0 to 100 percent. |

If `loopback` is absent, trgkASIO reads the legacy top-level keys `loopbackInputDevice`, `autoChangeOutputToLoopback`, and `loopbackVolume`.
If `loopback` is present, it takes precedence as a whole. Missing fields use the defaults above.
Saving preferences writes only the new format.

## Other settings

<img src="../imgs/settings_advanced.png" alt="Advanced tab of trgkASIO Preferences in Korean" width="400">

| Key | Default | Description |
| --- | --- | --- |
| `resetHotkey` | `""` | Shortcut to reset the output. Join modifiers (`Ctrl`, `Alt`, `Shift`, `Win`) and a key name with `+`, as in `Ctrl+Alt+R`. Leave empty to disable. |
| `language` | `"auto"` | Choose `"ko"` for Korean, `"en"` for English, or `"ja"` for Japanese. With `"auto"`, the settings window and tray menu follow the Windows display language and fall back to English. |
| `logLevel` | `"info"` | One of `"trace"`, `"debug"`, `"info"`, `"warn"`, or `"error"`. Trace and debug logs can grow very large. |
| `oldLogCount` | `5` | Number of previous log files to keep, from 0 to 99. |

## When changes take effect

**Reset output** reloads the settings file. Saving preferences from the tray menu triggers a reset automatically.
The reset switches to the selected main output at the current sample rate and buffer size.
For the main output, `(default device)` uses the Windows default captured at driver initialization, even during loopback redirection.
Only changes to `channelCount` require restarting the ASIO application.

## Main output connection

Connection settings belong to individual devices. To edit one, select the device by name under **Main output**.
You can switch back to **Windows default output** before saving. The override still applies whenever that device is the main output.

The main output uses the ASIO buffer size as its device period. Device events normally determine when the driver calls the ASIO host.

| Preferences | `outputBackendOverride` value | Connection methods in order |
| --- | --- | --- |
| Automatic (recommended) | Omit the device entry | WaveRT, WASAPI exclusive, KS streaming |
| WASAPI exclusive | `"wasapi"` | WASAPI exclusive |
| WDM-KS (experimental) | `"wdmks"` | WaveRT, KS streaming |

- WASAPI exclusive cannot open if the ASIO buffer duration is shorter than the device's minimum period (typically 3 ms).
- If the device is present but all connection attempts fail, trgkASIO displays a notification and continues without the main output.
- Extra outputs always use WASAPI shared mode, so they play slightly later than the main output.

## Log files

trgkASIO starts a new log at `%LOCALAPPDATA%\trgksoft\trgkASIO\trgkASIO.log` when the ASIO application starts.
The most recent previous log is `trgkASIO.1.log`, followed by `trgkASIO.2.log` and so on. Higher numbers indicate older logs.

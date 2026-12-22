# trgkASIO

[한국어](README.md) | English

trgkASIO is a virtual ASIO driver for Windows. It plays the sound of ASIO programs, such as rhythm games, on the earphones or speakers
you already use with low latency, and can send the same sound to other devices for recording or streaming.

- Use earphones, speakers and USB DACs as if they were ASIO devices
- Play the same sound on several devices, for example to record it with OBS
- Mix sound from other programs, such as Discord or a browser, into the ASIO sound

<img src="imgs/settings_sound.png" alt="The trgkASIO settings window" width="400">

The screenshots here are in Korean, but the settings window and the tray menu are also available in English.
They follow the Windows display language, and you can change it under `Language / 언어` on the `Advanced` tab.

## Installation

1. Download `Setup_trgkASIO.exe` from [Releases](https://github.com/phu54321/trgkASIO/releases/).
2. Run it to install. It needs administrator rights.

It works with both 32-bit and 64-bit ASIO programs.

> [!NOTE]
> Antivirus software has [wrongly reported](https://github.com/phu54321/trgkASIO/issues/3) the installer as malware before.
> Releases only contain files that GitHub Actions built from the public source code.
> If you are worried, download `trgkASIO-installer` yourself from a
> [GitHub Actions](https://github.com/phu54321/trgkASIO/actions/workflows/build.yml?query=branch%3Amaster) build. You need to be signed in to GitHub.

## Getting started

1. In the sound settings of your ASIO program, choose `trgkASIO` as the output device.
   See [below](#game-settings) for what this looks like in some games.
2. Check that you hear sound. At first it comes out of the Windows default output device.
3. Adjust the buffer size on the same screen. A smaller buffer means less latency, but if it is too small the sound cuts out or doesn't play at all.

To listen on another device, change the Windows default output device and restart the ASIO program.
You only need to choose the `Main output` in the settings window if you want a device other than the Windows default.

### <a id="game-settings"></a>Settings in each game

#### DJMAX RESPECT V

![DJMAX RESPECT V sound settings](imgs/djmax_settings.png)

#### EZ2ON REBOOT : R

![EZ2ON REBOOT : R sound settings](imgs/ez2on_settings.png)

#### beatoraja

![beatoraja sound settings](imgs/beatoraja_settings.png)

### Opening the settings window

While an ASIO program is running, choose `Preference` from the tray icon's menu. Saving reopens the output devices right away.
Changes to the main output and the number of channels need a restart of the ASIO program.

To change settings without running an ASIO program, start `trgkASIO Configurator` from the Start menu.

## Recording with OBS while hearing other programs

While an ASIO program is using the main output, two things don't work:

- OBS can't record the main output directly, because its sound doesn't go through the Windows mixer.
- Other programs, such as Discord or a browser, can't play sound on the main output.

The two parts of the settings window marked below solve both. If you only need one of them, set up just that part.

<img src="imgs/settings_recording.png" alt="Where to set the device to record and the sound of other programs" width="500">

Box 1 (red) is `Also play the same sound on`, and box 2 (green) is `Also play sound from other programs`.

This example is for USB earphones that are the Windows default output device. `Main output` is set to `Windows default output`, so the ASIO sound plays on the USB earphones.
The built-in speakers, which are otherwise unused, serve for OBS recording, and [VB-CABLE](https://vb-audio.com/Cable/) receives the sound of other programs.

Boxes 1 and 2 need two different devices, and neither can be the main output.

### <a id="obs-recording"></a>1. Recording with OBS

1. Click `Add` next to `Also play the same sound on`, and choose speakers you don't use.
2. Turn on `Mute on start (output for OBS recording)`. The speakers stay silent, but OBS still records the sound.
3. In OBS, add an `Audio Output Capture` source and choose the same speakers.

   <img src="imgs/obs_settings.png" alt="Speakers chosen in OBS Audio Output Capture" width="500">

The recording contains the ASIO sound together with the sound of other programs mixed in by part 2.
If you also use part 2, turn off `Desktop Audio` in OBS. Otherwise the sound of other programs may be recorded twice.

If you have no unused speakers, add VB-CABLE's `CABLE Input` instead, and choose `CABLE Output` as the microphone (input device) in your recording program.
Part 2 then needs a device other than `CABLE Input`.

### <a id="other-programs"></a>2. Hearing other programs

1. Turn on `Also play sound from other programs`.
2. Choose `CABLE Input` right below it. Other speakers that you don't use in part 1 also work.
3. Turn on `Make it the Windows default output while ASIO is in use`.
4. If other programs are too loud, lower the `Mixing volume`.

The Windows default output goes back to what it was when you close the ASIO program.
Programs that have their own output device setting don't switch automatically, so set their output device to the default.

## Troubleshooting

| Problem | What to try |
| --- | --- |
| The sound cuts out or is wrong | [Reset the output](#output-reset). If it happens often, use a larger buffer. |
| No sound at all | Use a larger buffer, or try another `Main output connection`. |
| The sound plays briefly and stops | Please open an [issue](https://github.com/phu54321/trgkASIO/issues) with the name of your ASIO program. |
| The recording is silent | Check that `Also play the same sound on` lists a device for recording, and that [OBS uses the same device](#obs-recording). |
| Other programs are silent | Follow [Hearing other programs](#other-programs). |

### <a id="output-reset"></a>Resetting the output

When the sound cuts out or is wrong, a reset reopens the output devices without closing the ASIO program. The sound stops briefly and comes back.

- **Tray menu**: choose `Reset output (reopen devices)` from the tray icon's menu.
- **Hotkey**: click the `Reset hotkey` box in the settings window, press the keys you want, and save. It is worth setting one, as you can then reset without leaving the game.
  There is no hotkey at first.

### Device compatibility

- If the manufacturer of your device provides an ASIO driver, I recommend using that one.
- Compatibility was mostly tested with USB DACs, such as Apple's USB-C to 3.5 mm adapter.
- I expect that many built-in sound cards won't reach a low enough latency. That was the case with Realtek Audio.

If a device doesn't work well, please let me know in an [issue](https://github.com/phu54321/trgkASIO/issues).

## Reporting bugs

1. On the `Advanced` tab of the settings window, set `Log level` to `trace`.
2. Restart the ASIO program and reproduce the problem.
3. Click `Open log folder` on the `Advanced` tab and find `trgkASIO.log`.
4. Open an [issue](https://github.com/phu54321/trgkASIO/issues), attach the log file, and tell me which device and ASIO program you use.

I'm okay with English, so feel free to leave issues even if you don't know Korean.
:) Nevertheless don't expect ETA: this is a hobby project.

## More settings

[docs/settings.md](docs/settings.md) (in Korean) covers everything in the settings file, the main output connections, and the log files.

## Building

Clone the repository with its submodules and build it with CMake. Only Visual Studio Community 2022 has been tested.

```bat
git clone --recursive https://github.com/phu54321/trgkASIO.git
cd trgkASIO
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --target BuildAll
```

See [build.yml](.github/workflows/build.yml) for how the installer is made.

## License

> NOTE: The license below only applies to the source code of TrgkASIO itself. the
> ASIO trademark and ASIO SDK are subject to specific license terms; see
> "Steinberg ASIO Licensing Agreement" in the ASIO SDK.
>
> ASIO is a trademark and software of Steinberg Media Technologies GmbH.

trgkASIO refers to code from these open source projects:

- ASIO2WASAPI: https://github.com/levmin/ASIO2WASAPI
- FlexASIO: https://github.com/dechamps/FlexASIO/
- PortAudio: http://www.portaudio.com/

trgkASIO itself is licensed under the [GPL 3.0](./LICENSE.txt).

## Acknowledgements

- [ASIO4ALL](https://asio4all.org/) (Michael Tippach): The idea of lowering latency by sending audio straight to the device
  through WDM-KS comes from ASIO4ALL. trgkASIO contains no ASIO4ALL code.

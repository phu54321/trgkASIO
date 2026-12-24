# trgkASIO

[한국어](README.md) | English

trgkASIO is a virtual ASIO driver for Windows. It gives you low-latency audio in rhythm games and other ASIO applications
with the headphones, speakers, or USB DAC you already use.

- Use your existing audio devices as ASIO outputs.
- Send the same audio to multiple devices to record or stream with OBS.
- Hear Discord calls, browser audio, and other apps alongside your game.

<img src="imgs/settings_sound.png" alt="The trgkASIO settings window" width="400">

The screenshots show the Korean interface. The settings window and system tray menu also support English and Japanese.
To change the language, use the `Language` list above the tabs. Click `OK`, then reopen the settings window.

## Installation

1. Download `Setup_trgkASIO.exe` from [Releases](https://github.com/phu54321/trgkASIO/releases/).
2. Run the installer. You'll need administrator privileges.

> [!NOTE]
> If you're concerned about [antivirus warnings](https://github.com/phu54321/trgkASIO/issues/3), you can [build from source](#building)
> or download the installer directly from [GitHub Actions](https://github.com/phu54321/trgkASIO/actions/workflows/build.yml?query=branch%3Amaster).
> Sign in to GitHub, open a successful build, and download `trgkASIO-installer` under `Artifacts`.
> This is the same installer published on the Releases page.

## Getting started

1. Open the audio settings in your game or app and select `trgkASIO` as the output device.
   See the [game-specific examples](#game-settings) below.
2. Make sure you can hear audio through your default Windows output device.
3. Adjust the buffer size on the same screen. Smaller buffers reduce latency, but a buffer that's too small can cause dropouts or silence.

During playback, hover over the trgkASIO icon in the system tray to see the sample rate, buffer sizes, and main output latency.

<img src="imgs/tray_tooltip.png" alt="System tray tooltip showing the sample rate, buffer sizes, and output latency" width="368">

To switch devices while your app is running, select a device under `Main output` in the trgkASIO settings and save.
`Windows default output` refers to the device that was the default when your ASIO app started.

### <a id="game-settings"></a>Game-specific settings

#### DJMAX RESPECT V

![DJMAX RESPECT V sound settings](imgs/djmax_settings.png)

#### EZ2ON REBOOT : R

![EZ2ON REBOOT : R sound settings](imgs/ez2on_settings.png)

#### beatoraja

![beatoraja sound settings](imgs/beatoraja_settings.png)

### Opening the settings window

While your ASIO app is running, select `Preferences` from the trgkASIO system tray menu (`설정 / Settings` in the Korean screenshot).
You can also open `trgkASIO Configurator` from the Start menu without launching an ASIO app.

<img src="imgs/tray_menu.png" alt="trgkASIO tray menu with settings, log, and output reset options" width="290">

When you save your settings, trgkASIO immediately reopens the output devices.
Only changes to the channel count require restarting your ASIO app.

To change `Main output connection`, first select the device by name under `Main output`.
Each device keeps its own setting, so you can switch back to `Windows default output` before saving.

## Recording with OBS and listening to other apps

While your ASIO app is using the main output, OBS can't capture audio from that device directly because ASIO audio bypasses the Windows mixer.
Other apps like Discord and your browser can't play audio through that device either.

Use section 1 below to record with OBS and section 2 to hear audio from other apps. You can use either feature on its own.
Each one needs a device separate from the main output. If you use both, choose a different device for each.

<img src="imgs/settings_recording.png" alt="Settings for OBS recording and audio from other apps" width="500">

The screenshot shows `Additional outputs` in red (1) and `Mix in audio from other apps` in green (2).

In this example, `Main output` is set to `Windows default output`, so game audio goes to the USB earphones selected as the default device in Windows.
The built-in speakers provide a separate output for OBS to capture, and [VB-CABLE](https://vb-audio.com/Cable/) routes audio from other apps to trgkASIO.

### <a id="obs-recording"></a>1. Recording with OBS

1. Click `Add` next to `Additional outputs` and select a pair of speakers you aren't using.
2. Enable `Mute on startup (for OBS recording)`. The speakers stay silent, but OBS can still capture the audio.

   <img src="imgs/settings_mute.png" alt="Speaker selection with Mute on startup enabled" width="380">

3. In OBS, add an `Audio Output Capture` source and select the same speakers.

   <img src="imgs/obs_settings.png" alt="Speakers chosen in OBS Audio Output Capture" width="500">

If you also [mix in audio from other apps](#other-programs), OBS will capture it along with your ASIO audio.
Turn off `Desktop Audio` in OBS to avoid recording those apps twice.

If you don't have spare speakers, add VB-CABLE's `CABLE Input` instead and select `CABLE Output` as the microphone input in your recording app.
You'll then need a different device for section 2.

### <a id="other-programs"></a>2. Mixing in audio from other apps

1. Enable `Mix in audio from other apps`.
2. Select `CABLE Input` from the list below. You can also use speakers that aren't assigned to the main output or used for recording.
3. Enable `Use this device as the Windows default output while ASIO is active`.
4. If other apps are too loud, lower `Volume for other apps`.

When you close your ASIO app, trgkASIO restores your previous default output device in Windows.
If an app is set to use a specific device, it won't switch automatically. Set its audio output to the system default.

## Troubleshooting

| Problem | What to try |
| --- | --- |
| Audio cuts out or sounds distorted | [Reset the output](#output-reset). If the problem persists, increase the buffer size. |
| No audio | Increase the buffer size or try a different `Main output connection` setting. |
| Audio plays briefly, then stops | Open an [issue](https://github.com/phu54321/trgkASIO/issues) and include the name of your ASIO app. |
| The recording is silent | Check that your recording device is listed under `Additional outputs` and that [OBS is set to capture the same device](#obs-recording). |
| Other apps are silent | Follow the steps for [mixing in audio from other apps](#other-programs). |

### <a id="output-reset"></a>Resetting the output

If audio cuts out or sounds distorted, you can reopen the output devices without restarting your ASIO app.
Playback will pause briefly during the reset.

- **From the system tray**, select `Reset output (reopen devices)` from the trgkASIO menu.
- **To set up a hotkey**, click the `Output reset hotkey` field in the settings window, press your preferred key combination, and save.
  No hotkey is assigned by default. Once you've set one, you can reset the output without leaving your game.

### Device compatibility

- If your device manufacturer provides an ASIO driver, I recommend using it.
- I've tested trgkASIO primarily with USB DACs, including Apple's USB-C to 3.5 mm adapter.
- Some built-in sound cards may still have too much latency for rhythm games. That was my experience with Realtek Audio.

If you run into problems with a particular device, please [open an issue](https://github.com/phu54321/trgkASIO/issues).

## Reporting bugs

1. In the settings window, open the `Advanced` tab and set `Log level` to `trace`.
2. Restart your ASIO app and reproduce the problem.
3. On the `Advanced` tab, click `Open log folder` and locate `trgkASIO.log`.
4. Open an [issue](https://github.com/phu54321/trgkASIO/issues), attach the log file, and tell me which audio device and ASIO app you're using.

Feel free to open issues in English or Korean! :)
This is a hobby project, so I can't promise a timeline for fixes.

## More settings

The [settings reference](docs/settings.md) covers all configuration options, main output connections, and log files.

## Building

Clone the repository with its submodules and build it with CMake. I've only tested the build with Visual Studio Community 2022.

```bat
git clone --recursive https://github.com/phu54321/trgkASIO.git
cd trgkASIO
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --target BuildAll
```

For instructions on building the installer, see [build.yml](.github/workflows/build.yml).

## License

> NOTE: The license below only applies to the source code of TrgkASIO itself. the
> ASIO trademark and ASIO SDK are subject to specific license terms; see
> "Steinberg ASIO Licensing Agreement" in the ASIO SDK.
>
> ASIO is a trademark and software of Steinberg Media Technologies GmbH.

I used code from the following open source projects as a reference:

- ASIO2WASAPI: https://github.com/levmin/ASIO2WASAPI
- FlexASIO: https://github.com/dechamps/FlexASIO/
- PortAudio: http://www.portaudio.com/

trgkASIO itself is licensed under the [GPL 3.0](./LICENSE.txt).

## Acknowledgements

- [ASIO4ALL](https://asio4all.org/) (Michael Tippach): The idea of lowering latency by sending audio straight to the device
  through WDM-KS comes from ASIO4ALL. trgkASIO contains no ASIO4ALL code.

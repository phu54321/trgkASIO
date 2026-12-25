cmake_minimum_required(VERSION 3.22)
project(trgkASIO)

set(CMAKE_CXX_STANDARD 17)

add_compile_definitions(
        _SILENCE_ALL_MS_EXT_DEPRECATION_WARNINGS
        WIN32_LEAN_AND_MEAN
        VC_EXTRALEAN
        NOMINMAX  # disable min/max macros
)

# Read sources as UTF-8 whatever the system code page is.
add_compile_options("$<$<AND:$<CXX_COMPILER_ID:MSVC>,$<COMPILE_LANGUAGE:C,CXX>>:/utf-8>")

#set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    message("Debug mode")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/Build-Debug)
    #    set(TRACY_ENABLE OFF)
    set(TRACY_ENABLE ON)
    set(TRACY_ON_DEMAND ON)
elseif (CMAKE_BUILD_TYPE STREQUAL "Release")
    message("Release mode")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/Build-Release)
    set(TRACY_ENABLE OFF)
elseif (CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    message("RelWithDebInfo mode")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/Build-RelWithDebInfo)
    set(TRACY_ENABLE OFF)
else ()
    message(FATAL_ERROR "Error: Only Debug/Release mode supported, but got ${CMAKE_BUILD_TYPE}")
endif ()

add_subdirectory(Source/lib/tracy)

set(SPDLOG_WCHAR_SUPPORT ON CACHE BOOL "" FORCE)
set(SPDLOG_WCHAR_FILENAMES ON CACHE BOOL "" FORCE)
add_subdirectory(Source/lib/spdlog EXCLUDE_FROM_ALL)


# Driver code without the DLL entry points, shared by the DLL and the tests.
add_library(trgkASIOCore STATIC
        Source/lib/r8brain_free_src/r8bbase.cpp

        Source/logging/BackgroundLogSink.cpp
        Source/logging/logger.cpp

        Source/devices/AudioDevices.cpp
        Source/devices/VolumeRAII.cpp

        Source/utils/SynchronizedClock.cpp
        Source/utils/accurateTime.cpp
        Source/utils/hexdump.cpp
        Source/utils/homeDirFilePath.cpp
        Source/utils/utf8convert.cpp
        Source/utils/w32StringGetter.cpp

        Source/res/ResourceLoad.cpp

        Source/stream/MixLevel.cpp
        Source/stream/OutputGraph.cpp
        Source/stream/PreparedState.cpp
        Source/stream/RunningState.cpp
        Source/stream/clampSample.cpp

        Source/ui/DialogLayout.cpp
        Source/ui/Hotkey.cpp
        Source/ui/HotkeyBox.cpp
        Source/ui/LayoutDialog.cpp
        Source/ui/tray/MessageWindow.cpp
        Source/ui/tray/TrayHandler.cpp
        Source/ui/VisualStyles.cpp

        Source/ui/settings/AdvancedPage.cpp
        Source/ui/settings/DeviceList.cpp
        Source/ui/settings/DevicePickerDialog.cpp
        Source/ui/settings/SoundPage.cpp
        Source/pref/UserPref.cpp
        Source/ui/settings/UserPrefGUI.cpp

        Source/asio/TrgkASIO.cpp
        Source/asio/TrgkASIOImpl.cpp

        Source/audioInputs/wasapiOutputLoopback/WASAPIOutputLoopbackSource.cpp
        Source/audioInputs/wasapiOutputLoopback/OutputRedirect.cpp
        Source/audioOutputs/OutputRing.cpp
        Source/audioOutputs/WASAPIOutput/WASAPIOutputEvent.cpp
        Source/audioOutputs/WASAPIOutput/createOutputIAudioClient.cpp
        Source/audioOutputs/WASAPIOutput/WasapiExclusiveStream.cpp
        Source/audioOutputs/WdmKs/KsFilter.cpp
        Source/audioOutputs/WdmKs/WaveRTPin.cpp
        Source/audioOutputs/WdmKs/WaveRTStream.cpp
        Source/audioOutputs/WdmKs/KsStreamingStream.cpp
        Source/audioOutputs/WdmKs/WdmKsStream.cpp
        Source/audioOutputs/Direct/DirectOutput.cpp)

target_compile_definitions(trgkASIOCore PUBLIC UNICODE _UNICODE)
target_include_directories(trgkASIOCore PUBLIC
        Source
        Source/lib/ASIOSDK/common
        Source/lib/tracy/public
        )
target_link_libraries(trgkASIOCore PUBLIC spdlog::spdlog_header_only Avrt.lib winmm.lib comctl32.lib uxtheme.lib imm32.lib ksuser.lib)
if (TRACY_ENABLE)
    target_link_libraries(trgkASIOCore PUBLIC Tracy::TracyClient)
endif ()

# Main driver
add_library(trgkASIO SHARED
        Source/dllentry/dllmain.cpp
        Source/dllentry/register.cpp
        Source/dllentry/COMBaseClasses.cpp

        Source/res/resource.rc
        Source/TrgkASIO.def)
target_link_libraries(trgkASIO PRIVATE trgkASIOCore)

add_custom_target(BuildAll)
add_dependencies(BuildAll trgkASIO)

# Unit testing
add_executable(test_main
        Source/dllentry/COMBaseClasses.cpp
        Tests/audio/test_clocks.cpp
        Tests/audio/test_preparedstate.cpp
        Tests/audio/test_loopback.cpp
        Tests/audio/test_mixlevel.cpp
        Tests/audio/test_outputring.cpp
        Tests/pref/test_userpref.cpp
        Tests/pref/test_loopback.cpp
        Tests/pref/test_outputs.cpp
        Tests/utils/test_atomicsave.cpp
        Tests/utils/test_ringbuffer.cpp
        Tests/ui/test_dialoglayout.cpp
        Tests/ui/test_hotkey.cpp
        Tests/logging/test_logger.cpp
        Tests/test_main.cpp
        )
target_include_directories(test_main PRIVATE Tests)
target_link_libraries(test_main PRIVATE trgkASIOCore)

# Drives the real settings window, with the settings file in a temporary folder.
add_executable(test_prefgui
        Tests/prefgui/main.cpp
        Tests/prefgui/PrefWindow.cpp
        Tests/prefgui/test_settings.cpp
        Tests/prefgui/test_outputs.cpp
        Tests/prefgui/test_tray.cpp
        Source/res/resource.rc
        )
target_include_directories(test_prefgui PRIVATE Tests)
target_link_libraries(test_prefgui PRIVATE trgkASIOCore)

# gui testing
if (CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_executable(Configurator WIN32
            Source/res/resource.rc
            Source/ui/settings/AdvancedPage.cpp
            Source/ui/settings/DeviceList.cpp
            Source/ui/settings/DevicePickerDialog.cpp
            Source/ui/settings/SoundPage.cpp
            Source/pref/UserPref.cpp
            Source/ui/settings/UserPrefGUI.cpp

            Source/utils/homeDirFilePath.cpp
            Source/utils/utf8convert.cpp
            Source/utils/w32StringGetter.cpp

            Source/ui/DialogLayout.cpp
            Source/ui/Hotkey.cpp
            Source/ui/HotkeyBox.cpp
            Source/ui/LayoutDialog.cpp
            Source/ui/VisualStyles.cpp

            Source/logging/BackgroundLogSink.cpp
            Source/logging/logger.cpp

            Source/devices/AudioDevices.cpp
    )
    target_include_directories(Configurator PRIVATE Source)
    target_link_libraries(Configurator PRIVATE spdlog::spdlog_header_only comctl32.lib uxtheme.lib imm32.lib)
    target_compile_definitions(Configurator PUBLIC
            UNICODE
            _UNICODE
            TRGKASIO_PREFGUI_MAIN
            )
    add_dependencies(BuildAll Configurator)
endif ()

if (CMAKE_SIZEOF_VOID_P EQUAL 8)
    # 64-bit mode
    message("x64 target")
    set_target_properties(trgkASIO
            PROPERTIES
            OUTPUT_NAME "trgkASIO64"
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/x64"
    )
endif ()

# WaveRT probe
add_subdirectory(Tools/wavert)

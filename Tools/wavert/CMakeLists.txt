# Standalone WaveRT (WDM/KS) render probe, independent of the driver code.
add_executable(test_wavert
        main.cpp
        KsFilter.cpp
        WaveRTPin.cpp
        )
target_compile_definitions(test_wavert PRIVATE UNICODE _UNICODE)
target_link_libraries(test_wavert PRIVATE ksuser.lib ole32.lib)

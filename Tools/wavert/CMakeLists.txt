# WaveRT (WDM/KS) render probe on top of the driver's KS code.
add_executable(test_wavert main.cpp)
target_link_libraries(test_wavert PRIVATE trgkASIOCore ole32.lib)

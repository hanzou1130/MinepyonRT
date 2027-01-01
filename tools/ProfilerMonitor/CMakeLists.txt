cmake_minimum_required(VERSION 3.16)
project(ProfilerMonitor LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Profiler Monitor requires Windows.")
endif()

add_executable(ProfilerMonitor WIN32 Main.cpp SerialReceiver.cpp ProfilerProtocol.cpp)
target_compile_features(ProfilerMonitor PRIVATE cxx_std_17)
target_compile_definitions(ProfilerMonitor PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(ProfilerMonitor PRIVATE comctl32 advapi32 shell32 msimg32)

add_executable(ProfilerMonitorTests tests/ProfilerProtocolTests.cpp ProfilerProtocol.cpp)
target_compile_features(ProfilerMonitorTests PRIVATE cxx_std_17)
target_include_directories(ProfilerMonitorTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_options(ProfilerMonitor PRIVATE /W4 /WX /utf-8)
    target_compile_options(ProfilerMonitorTests PRIVATE /W4 /WX /utf-8)
    set_property(TARGET ProfilerMonitor ProfilerMonitorTests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

enable_testing()
add_test(NAME ProfilerProtocol COMMAND ProfilerMonitorTests)

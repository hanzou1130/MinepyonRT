file(GLOB_RECURSE PROJECT_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/src/*.c"
    "${CMAKE_SOURCE_DIR}/src/*.asm"
)

foreach(SOURCE_FILE IN LISTS PROJECT_SOURCES)
    if(SOURCE_FILE MATCHES "\\.asm$")
        set_source_files_properties("${SOURCE_FILE}" PROPERTIES LANGUAGE ASM)
    endif()
endforeach()

add_executable(${PROJECT_NAME} ${PROJECT_SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE
    "${RENESAS_CCRH_ROOT}/inc"
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/APP"
    "${CMAKE_SOURCE_DIR}/src/APP/ThreadADC"
    "${CMAKE_SOURCE_DIR}/src/APP/ThreadBME"
    "${CMAKE_SOURCE_DIR}/src/APP/ThreadENC"
    "${CMAKE_SOURCE_DIR}/src/APP/ThreadINT"
    "${CMAKE_SOURCE_DIR}/src/APP/ThreadUDS"
    "${CMAKE_SOURCE_DIR}/src/Kernel"
    "${CMAKE_SOURCE_DIR}/src/Kernel/Debug"
    "${CMAKE_SOURCE_DIR}/src/Kernel/Mutex"
    "${CMAKE_SOURCE_DIR}/src/Kernel/DLINK"
    "${CMAKE_SOURCE_DIR}/src/Kernel/Queue"
    "${CMAKE_SOURCE_DIR}/src/Kernel/Profiler"
    "${CMAKE_SOURCE_DIR}/src/MCAL"
    "${CMAKE_SOURCE_DIR}/src/MCAL/ADC"
    "${CMAKE_SOURCE_DIR}/src/MCAL/CGC"
    "${CMAKE_SOURCE_DIR}/src/MCAL/CAN"
    "${CMAKE_SOURCE_DIR}/src/MCAL/CSIG"
    "${CMAKE_SOURCE_DIR}/src/MCAL/CSIH"
    "${CMAKE_SOURCE_DIR}/src/MCAL/ENC"
    "${CMAKE_SOURCE_DIR}/src/MCAL/Flash"
    "${CMAKE_SOURCE_DIR}/src/MCAL/ICU"
    "${CMAKE_SOURCE_DIR}/src/MCAL/INTP"
    "${CMAKE_SOURCE_DIR}/src/MCAL/OSTM"
    "${CMAKE_SOURCE_DIR}/src/MCAL/PORT"
    "${CMAKE_SOURCE_DIR}/src/MCAL/RIIC"
    "${CMAKE_SOURCE_DIR}/src/MCAL/RLIN3"
    "${CMAKE_SOURCE_DIR}/src/MCAL/STBC"
    "${CMAKE_SOURCE_DIR}/src/MCAL/TAUJ"
    "${CMAKE_SOURCE_DIR}/src/VDI"
    "${CMAKE_SOURCE_DIR}/src/VDI/BME"
    "${CMAKE_SOURCE_DIR}/src/VDI/LCD"
    "${CMAKE_SOURCE_DIR}/src/VDI/SR04"
    "${CMAKE_SOURCE_DIR}/src/VDI/LED"
)

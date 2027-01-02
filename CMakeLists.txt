cmake_minimum_required(VERSION 3.16)

option(MINEPYONRT_BUILD_HOST_TESTS "Build host-side C tests" OFF)

if(MINEPYONRT_BUILD_HOST_TESTS)
    project(MinepyonRT LANGUAGES C)

    include(CTest)
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_C_STANDARD_REQUIRED ON)

    file(GLOB HOST_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*_test.c"
    )

    foreach(TEST_SOURCE IN LISTS HOST_TEST_SOURCES)
        get_filename_component(TEST_NAME "${TEST_SOURCE}" NAME_WE)
        add_executable("${TEST_NAME}" "${TEST_SOURCE}")
        target_include_directories("${TEST_NAME}" PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP/ThreadADC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP/ThreadBME"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP/ThreadENC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP/ThreadINT"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/APP/ThreadUDS"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Debug"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Mutex"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/DLINK"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Queue"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Profiler"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/ADC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/CGC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/CAN"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/CSIG"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/CSIH"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/ENC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/Flash"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/ICU"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/INTP"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/OSTM"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/PORT"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/RIIC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/RLIN3"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/STBC"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/MCAL/TAUJ"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/VDI"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/VDI/BME"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/VDI/LCD"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/VDI/SR04"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/VDI/LED"
        )
        if(TEST_NAME STREQUAL "flash_test")
            target_include_directories("${TEST_NAME}" PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/flash_stubs"
            )
        endif()
        if(TEST_NAME STREQUAL "queue_test")
            target_sources("${TEST_NAME}" PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Queue/Queue.c"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/DLINK/DLINK.c"
            )
        endif()
        if(TEST_NAME STREQUAL "dlink_test")
            target_sources("${TEST_NAME}" PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/DLINK/DLINK.c"
            )
        endif()
        if(TEST_NAME STREQUAL "mutex_standalone_test")
            target_sources("${TEST_NAME}" PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Kernel/Mutex/Mutex.c"
            )
        endif()
        add_test(NAME "${TEST_NAME}" COMMAND "${TEST_NAME}")
    endforeach()
else()
    project(MinepyonRT LANGUAGES C ASM)

    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION FALSE)

    include("${CMAKE_CURRENT_LIST_DIR}/cmake/GeneratedCfg.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/GeneratedSrc.cmake")

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/rom_usage.ps1"
            -Map "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.map"
        VERBATIM)

    # CC-RH writes no depfile; rebuild every object when any header changes.
    file(GLOB_RECURSE PROJECT_HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
    set_source_files_properties(${PROJECT_SOURCES} PROPERTIES OBJECT_DEPENDS "${PROJECT_HEADERS}")
endif()

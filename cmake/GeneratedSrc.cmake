file(GLOB_RECURSE PROJECT_SOURCES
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
    "${CMAKE_SOURCE_DIR}/src/MCAL"
    "${CMAKE_SOURCE_DIR}/src/IOD"
)

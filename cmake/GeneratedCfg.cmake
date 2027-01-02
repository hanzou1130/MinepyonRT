set(COMMON_OPTIONS "-c -Xcpu=g3kh -g -gdb_compatible -goptimize -Xcharacter_set=utf8 -Xmsg_lang=english -Osize")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${COMMON_OPTIONS} -lang=c99")
set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} ${COMMON_OPTIONS}")
set(CMAKE_C_COMPILE_OBJECT
    "${CMAKE_C_COMPILER} ${CMAKE_C_FLAGS} <INCLUDES> -o<OBJECT> <SOURCE>")
set(CMAKE_ASM_COMPILE_OBJECT
    "${CMAKE_ASM_COMPILER} ${CMAKE_ASM_FLAGS} <INCLUDES> -o<OBJECT> <SOURCE>")

set(CMAKE_EXE_LIB_INCLUDES
    "-library=\"${CMAKE_CCRH_LIB_PATH}/v850e3v5/rhs8n.lib\" -library=\"${CMAKE_CCRH_LIB_PATH}/v850e3v5/libmalloc.lib\"")
# Reserve the upper F1KM-S1 retention RAM after the current BSS and stack.
set(CMAKE_EXE_LINKER_FLAGS
    "-form=absolute -output=${PROJECT_NAME}.abs -list -show=symbol -optimize=symbol_delete -entry=_ResetVector -start=RESET,EIINTTBL/0,.const,.INIT_DSEC.const,.INIT_BSEC.const,.text,.data/08000,.data.R,.bss,.stack.bss/0FEDE8000,.retention/0FEDFC000 -rom=.data=.data.R -nologo -nomessage")
set(CMAKE_C_LINK_EXECUTABLE
    "\"${CMAKE_LINKER}\" ${CMAKE_EXE_LINKER_FLAGS} ${CMAKE_EXE_LIB_INCLUDES} <OBJECTS>")
set(CMAKE_C_USE_RESPONSE_FILE_FOR_OBJECTS 0)

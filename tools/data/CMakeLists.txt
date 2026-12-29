# The dat dumper: reads EMPIRES2.DAT through genieutils and prints the tables
# the extractors use as JSON. Built by datfile.py.
cmake_minimum_required(VERSION 3.16)
project(OpenAoKDataTools CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GUTILS_TOOLS OFF CACHE BOOL "" FORCE)
set(GUTILS_TEST OFF CACHE BOOL "" FORCE)
set(GUTILS_STATIC ON CACHE BOOL "" FORCE)
# genieutils' sources; a build for Windows names a copy with its extern/
# win-iconv added (windows/build.sh).
set(GENIEUTILS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/genieutils" CACHE PATH "genieutils' sources")
add_subdirectory(${GENIEUTILS_DIR} genieutils)

add_executable(dump_dat dump_dat.cpp)
target_include_directories(dump_dat PRIVATE ${GENIEUTILS_DIR}/include ${GENIEUTILS_DIR}/extern/miniz)
target_link_libraries(dump_dat PRIVATE genieutils)
if(MINGW)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../windows/dump_dat.rc")
        set(DUMPDAT_RES "${CMAKE_CURRENT_BINARY_DIR}/dump_dat.rc.obj")
        add_custom_command(
            OUTPUT "${DUMPDAT_RES}"
            COMMAND "${CMAKE_RC_COMPILER}"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/../../windows"
                -O coff
                -i "${CMAKE_CURRENT_SOURCE_DIR}/../../windows/dump_dat.rc"
                -o "${DUMPDAT_RES}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/../../windows/dump_dat.rc"
                "${CMAKE_CURRENT_SOURCE_DIR}/../../windows/OpenAoK.manifest"
            COMMENT "Compiling Windows PE metadata and manifest for dump_dat.exe")
        set_source_files_properties("${DUMPDAT_RES}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
        target_sources(dump_dat PRIVATE "${DUMPDAT_RES}")
    endif()
    target_compile_options(dump_dat PRIVATE
        $<$<COMPILE_LANGUAGE:C,CXX>:-fstack-protector-strong>
        $<$<COMPILE_LANGUAGE:C,CXX>:-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/../..=.>)
    target_link_libraries(dump_dat PRIVATE ssp)
    target_link_options(dump_dat PRIVATE
        -static-libgcc -static-libstdc++ -static
        -fstack-protector-strong
        -Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va -Wl,--tsaware
        -Wl,--no-insert-timestamp
        $<$<CONFIG:Release>:-Wl,-s>)
endif()

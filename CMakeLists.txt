cmake_minimum_required(VERSION 3.24)
project(Wild2Recomp LANGUAGES C)

option(WILD2RECOMP_SKIP_SHADERS "Skip the shader batch (Phases 1-3)" ON)

set(CMAKE_C_STANDARD 17)

add_library(wild2recomp_obj OBJECT
    src/main.c
    src/platform/log.c)
target_include_directories(wild2recomp_obj PRIVATE src)
target_compile_options(wild2recomp_obj PRIVATE -Wall -Wextra -Werror)
if(WILD2RECOMP_SKIP_SHADERS)
    target_compile_definitions(wild2recomp_obj PRIVATE WILD2RECOMP_SKIP_SHADERS=1)
endif()

# Link directly with ld.lld, in the order used by the kit's ref/pipeline.py.
set(KIT "${PS5_KIT}/kit")
set(SDK_LIB "${KIT}/sdk/target/lib")
set(ELF "${CMAKE_BINARY_DIR}/wild2recomp.elf")

file(READ "${KIT}/kit.json" KIT_JSON)
set(KIT_LINK_FLAGS)
string(JSON n LENGTH "${KIT_JSON}" link flags)
math(EXPR last "${n} - 1")
foreach(i RANGE ${last})
    string(JSON flag GET "${KIT_JSON}" link flags ${i})
    string(REPLACE "{kit}" "${KIT}" flag "${flag}")
    list(APPEND KIT_LINK_FLAGS "${flag}")
endforeach()

file(GLOB SDK_STUBS CONFIGURE_DEPENDS "${SDK_LIB}/*.so")

add_custom_command(
    OUTPUT "${ELF}"
    COMMAND "${PS5_LLD}" -m elf_x86_64 -pie --eh-frame-hdr -z max-page-size=0x4000
            -mllvm -emulated-tls
            -T "${KIT}/link/psbc/ps5-pie-unwind.ld" -L "${KIT}/link/native" -L "${SDK_LIB}"
            ${KIT_LINK_FLAGS}
            --version-script "${KIT}/link/native/app-symbols.map"
            --exclude-libs=ALL --gc-sections -e _start
            -o "${ELF}"
            "${KIT}/obj/app_crt.o" "$<TARGET_OBJECTS:wild2recomp_obj>"
            --start-group "${SDK_LIB}/libc++.a" "${SDK_LIB}/libc++abi.a" "${SDK_LIB}/libunwind.a"
            "${KIT}/lib/libclang_rt.builtins-x86_64.a" "${SDK_LIB}/libps5platform.a" --end-group
            --as-needed ${SDK_STUBS} --hash-style=gnu
    DEPENDS wild2recomp_obj $<TARGET_OBJECTS:wild2recomp_obj>
    COMMAND_EXPAND_LISTS VERBATIM)
add_custom_target(wild2recomp_elf ALL DEPENDS "${ELF}")

# eboot.bin needs ps5-native-tool (a host tool, not PS5 code).
find_program(PS5_NATIVE_TOOL ps5-native-tool
    HINTS "$ENV{PS5_NATIVE_TOOL_DIR}" "${CMAKE_SOURCE_DIR}/tools/bin")
if(NOT PS5_NATIVE_TOOL AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(PS5_NATIVE_TOOL "${PS5_KIT}/tools/bin/ps5-native-tool")
endif()

if(PS5_NATIVE_TOOL)
    set(APP "${CMAKE_BINARY_DIR}/PPSA99330")
    # title-local/ (not in Git) overrides title/: for personal artwork.
    file(GLOB_RECURSE TITLE_FILES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/title/*" "${CMAKE_SOURCE_DIR}/title-local/*")
    set(LOCAL_ART_COMMAND "${CMAKE_COMMAND}" -E true)
    if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/title-local")
        set(LOCAL_ART_COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_SOURCE_DIR}/title-local" "${APP}")
    endif()
    add_custom_command(
        OUTPUT "${APP}/eboot.bin"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${APP}/sce_module"
        COMMAND "${PS5_NATIVE_TOOL}" link --in "${ELF}" --out "${CMAKE_BINARY_DIR}/eboot.elf"
                --stub-dir "${SDK_LIB}" --module-sdk 0x02000009 --companion-sdk 0x08050001
                --file-name eboot.elf
        COMMAND "${PS5_NATIVE_TOOL}" self --sign --in "${CMAKE_BINARY_DIR}/eboot.elf"
                --out "${APP}/eboot.bin" --magic 0x1D3D154F
        COMMAND "${PS5_NATIVE_TOOL}" self --inspect --file "${APP}/eboot.bin"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_SOURCE_DIR}/title" "${APP}"
        COMMAND ${LOCAL_ART_COMMAND}
        COMMAND "${CMAKE_COMMAND}" -E copy "${KIT}/title/sce_module/libc.prx" "${APP}/sce_module/libc.prx"
        DEPENDS "${ELF}" ${TITLE_FILES}
        VERBATIM)
    add_custom_target(eboot ALL DEPENDS "${APP}/eboot.bin")
else()
    message(STATUS "ps5-native-tool not found: building wild2recomp.elf only")
endif()

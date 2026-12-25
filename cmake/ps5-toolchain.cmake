# Cross-compile for PS5 (x86_64-sie-ps5) with clang/lld 18 and ps5-kit-v1.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT PS5_KIT)
    if(DEFINED ENV{PS5_KIT})
        set(PS5_KIT "$ENV{PS5_KIT}")
    else()
        set(PS5_KIT "$ENV{HOME}/ps5-kit")
    endif()
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PS5_KIT)
if(NOT EXISTS "${PS5_KIT}/kit/kit.json")
    message(FATAL_ERROR "ps5-kit not found at ${PS5_KIT} (set PS5_KIT)")
endif()

set(PS5_LLVM_HINTS /opt/homebrew/opt/llvm@18/bin /usr/lib/llvm-18/bin)
find_program(PS5_CLANG NAMES clang-18 clang HINTS ${PS5_LLVM_HINTS} NO_DEFAULT_PATH REQUIRED)
find_program(PS5_LLD NAMES ld.lld-18 ld.lld HINTS ${PS5_LLVM_HINTS} NO_DEFAULT_PATH REQUIRED)

set(CMAKE_C_COMPILER "${PS5_CLANG}")
set(CMAKE_C_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Same as "target_flags" in kit.json.
set(CMAKE_C_FLAGS_INIT "-fvisibility-nodllstorageclass=default -isysroot ${PS5_KIT}/kit/sdk -isystem ${PS5_KIT}/kit/sdk/target/include -fno-stack-protector -fno-plt -femulated-tls -fdenormal-fp-math=ieee -march=znver2")

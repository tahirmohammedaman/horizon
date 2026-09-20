# Compiler configuration and CPU feature detection.

include(CheckCXXCompilerFlag)

# ---------------------------------------------------------------------------
# PEXT detection
#
# _pext_u64 is the fastest way to index sliding-attack tables, but it is
# microcoded and *dramatically* slower than plain magic multiplication on AMD
# Zen 1 and Zen 2 (family 0x17). Checking the BMI2 feature bit alone is not
# enough -- those CPUs advertise it and then run it at ~18 cycles.
#
# This is a compile-time switch rather than a runtime one on purpose: sliding
# attack lookup is the hottest function in move generation, and a runtime
# branch there costs more than it saves. NNUE SIMD selection, which happens
# once per evaluation rather than several times per node, does dispatch at
# runtime -- see engine/src/eval/nnue/simd.h when that lands.
# ---------------------------------------------------------------------------
function(_horizon_detect_pext out_var)
    set(${out_var} OFF PARENT_SCOPE)

    if(NOT EXISTS /proc/cpuinfo)
        return()
    endif()

    file(READ /proc/cpuinfo _cpuinfo)

    if(NOT _cpuinfo MATCHES "flags[^\n]*[ \t]bmi2[ \n]")
        return()
    endif()

    # Exclude Zen 1 / Zen 2.
    if(_cpuinfo MATCHES "vendor_id[ \t]*:[ \t]*AuthenticAMD")
        if(_cpuinfo MATCHES "cpu family[ \t]*:[ \t]*([0-9]+)")
            if(CMAKE_MATCH_1 EQUAL 23)
                message(STATUS "PEXT: BMI2 present but AMD family 23 (Zen 1/2) - using magics")
                return()
            endif()
        endif()
    endif()

    set(${out_var} ON PARENT_SCOPE)
endfunction()

if(HORIZON_PEXT STREQUAL "AUTO")
    _horizon_detect_pext(HORIZON_PEXT_ENABLED)
elseif(HORIZON_PEXT)
    set(HORIZON_PEXT_ENABLED ON)
else()
    set(HORIZON_PEXT_ENABLED OFF)
endif()
set(HORIZON_PEXT_ENABLED ${HORIZON_PEXT_ENABLED} CACHE INTERNAL "")

# ---------------------------------------------------------------------------
# LTO
# ---------------------------------------------------------------------------
set(HORIZON_LTO_ENABLED OFF)
if(HORIZON_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _ipo_ok OUTPUT _ipo_msg)
    if(_ipo_ok)
        set(HORIZON_LTO_ENABLED ON)
    else()
        message(STATUS "LTO unavailable: ${_ipo_msg}")
    endif()
endif()
set(HORIZON_LTO_ENABLED ${HORIZON_LTO_ENABLED} CACHE INTERNAL "")

# ---------------------------------------------------------------------------
# horizon_apply_flags(<target>)
# ---------------------------------------------------------------------------
function(horizon_apply_flags target)
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wshadow -Wcast-qual -Wnon-virtual-dtor
        -Wno-unused-parameter
        $<$<CONFIG:Release>:-O3>
        $<$<CONFIG:RelWithDebInfo>:-O2 -g>
        $<$<CONFIG:Debug>:-O0 -g>
    )

    if(HORIZON_NATIVE)
        check_cxx_compiler_flag("-march=native" _has_march_native)
        if(_has_march_native)
            target_compile_options(${target} PRIVATE -march=native)
        endif()
    else()
        # Deployment baseline: AVX2-era. Anything newer is picked at runtime
        # by the NNUE SIMD dispatcher.
        target_compile_options(${target} PRIVATE -march=x86-64-v3)
    endif()

    if(HORIZON_PEXT_ENABLED)
        target_compile_definitions(${target} PRIVATE HORIZON_PEXT)
        if(NOT HORIZON_NATIVE)
            target_compile_options(${target} PRIVATE -mbmi2)
        endif()
    endif()

    if(HORIZON_TUNE)
        target_compile_definitions(${target} PRIVATE HORIZON_TUNE)
    endif()

    if(HORIZON_TEXEL)
        target_compile_definitions(${target} PRIVATE HORIZON_TEXEL)
    endif()

    if(HORIZON_LTO_ENABLED)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Sanitize")
        target_compile_options(${target} PRIVATE
            -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

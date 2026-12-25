# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
cmake_minimum_required(VERSION 3.21)

set(SND2LPT_TARGET "py32" CACHE STRING "Target MCU: py32, ch32v003, or rp2040")
set(CH32_EDITION "psg" CACHE STRING "CH32V003 edition: psg, opl2, midi, or boot")

if(SND2LPT_TARGET STREQUAL "rp2040")
    # The Pico SDK selects its own toolchain and must load before project().
    include("$ENV{PICO_SDK_PATH}/pico_sdk_init.cmake")
elseif(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(SND2LPT_TARGET STREQUAL "ch32v003")
        set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/riscv-none-elf.cmake"
            CACHE FILEPATH "Bare-metal RISC-V GCC toolchain file")
    else()
        set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/arm-none-eabi.cmake"
            CACHE FILEPATH "Bare-metal ARM GCC toolchain file")
    endif()
endif()

project(SND2LPT LANGUAGES C ASM)

if(SND2LPT_TARGET STREQUAL "rp2040")
    add_subdirectory(rp2040)
    return()
endif()

if(SND2LPT_TARGET STREQUAL "ch32v003")
    string(TOUPPER "ch32${CH32_EDITION}" OUT_NAME)
    set(ARCH_FLAGS -march=rv32ec_zicsr -mabi=ilp32e)
    set(INC_DIRS ch32 py32)
    if(CH32_EDITION STREQUAL "boot")
        set(LD_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/ch32/ch32v003_boot.ld")
        set(SOURCES
            ch32/boot_startup.S
            ch32/boot_ch32v003.c
        )
        set(COMPILE_DEFS "")
    else()
        set(LD_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/ch32/ch32v003f4.ld")
        set(SOURCES
            ch32/startup_ch32v003.S
            ch32/main.c
            ch32/ch32_hal.c
            ch32/ch32_devices.c
        )
        if(CH32_EDITION STREQUAL "opl2")
            list(APPEND SOURCES py32/opl2_fast.c ch32/opl2_fm_rv32.S)
            set(COMPILE_DEFS CH32_EDITION_OPL2=1 OPL2_COMPACT_TABLES=1 OPL2_SAMPLE_RATE_24K=1)
        elseif(CH32_EDITION STREQUAL "midi")
            list(APPEND SOURCES py32/midi_synth.c ch32/midi_kernel_rv32.S)
            set(COMPILE_DEFS CH32_EDITION_MIDI=1 MIDI_COMPACT_LOG=1)
        elseif(CH32_EDITION STREQUAL "psg")
            list(APPEND SOURCES py32/square_synth.c py32/ay_synth.c)
            set(COMPILE_DEFS CH32_EDITION_PSG=1)
        else()
            message(FATAL_ERROR "Unsupported CH32_EDITION='${CH32_EDITION}' (expected psg, opl2, midi, or boot)")
        endif()
    endif()
elseif(SND2LPT_TARGET STREQUAL "py32")
    set(OUT_NAME "SND2LPT")
    set(LD_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/py32/py32f003f18.ld")
    set(ARCH_FLAGS -mcpu=cortex-m0plus -mthumb)
    set(INC_DIRS py32)
    set(COMPILE_DEFS "")
    set(SOURCES
        py32/main.c
        py32/py32_hal.c
        py32/py32_devices.c
        py32/py32_lpt_flash.c
        py32/square_synth.c
        py32/cms_kernel_m0.S
        py32/ay_synth.c
        py32/ay_kernel_m0.S
        py32/sid_synth.c
        py32/sid_kernel_m0.S
        py32/midi_synth.c
        py32/midi_kernel_m0.S
        py32/opl2_fast.c
        py32/opl2_kernels_m0.S
    )
else()
    message(FATAL_ERROR "Unknown SND2LPT_TARGET: ${SND2LPT_TARGET}")
endif()

add_executable(${OUT_NAME}.elf ${SOURCES})
target_include_directories(${OUT_NAME}.elf PRIVATE ${INC_DIRS})
target_compile_definitions(${OUT_NAME}.elf PRIVATE ${COMPILE_DEFS})

target_compile_options(${OUT_NAME}.elf PRIVATE
    ${ARCH_FLAGS}
    $<$<COMPILE_LANGUAGE:C>:-O2 -std=c11 -ffreestanding -ffunction-sections -fdata-sections -Wall -Wextra -Werror>
)

target_link_options(${OUT_NAME}.elf PRIVATE
    ${ARCH_FLAGS}
    -T${LD_SCRIPT}
    -nostdlib
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${OUT_NAME}.map
)

target_link_libraries(${OUT_NAME}.elf PRIVATE gcc)

set_target_properties(${OUT_NAME}.elf PROPERTIES
    LINK_DEPENDS "${LD_SCRIPT}"
)

add_custom_command(TARGET ${OUT_NAME}.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${OUT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${OUT_NAME}.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${OUT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${OUT_NAME}.hex
    COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:${OUT_NAME}.elf>
    COMMENT "Generating ${OUT_NAME}.bin and ${OUT_NAME}.hex"
)

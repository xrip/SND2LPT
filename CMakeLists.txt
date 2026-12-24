# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/arm-none-eabi.cmake"
        CACHE FILEPATH "Bare-metal ARM GCC toolchain file")
endif()

project(py32vox LANGUAGES C ASM)

option(PY32VOX_BENCH "Enable UART1 (PA2/PA3) console, synth benchmark, and HW self-test" OFF)

set(PY32_LD_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/py32/py32f003f18.ld")

add_executable(py32vox.elf
    py32/main.c
    py32/py32vox_hal.c
    py32/py32vox_devices.c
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

target_include_directories(py32vox.elf PRIVATE py32)

target_compile_definitions(py32vox.elf PRIVATE
    PY32VOX_BENCH=$<BOOL:${PY32VOX_BENCH}>
)

target_compile_options(py32vox.elf PRIVATE
    -mcpu=cortex-m0plus
    -mthumb
    $<$<COMPILE_LANGUAGE:C>:-O2 -std=c11 -ffreestanding -ffunction-sections -fdata-sections -Wall -Wextra -Werror>
)

target_link_options(py32vox.elf PRIVATE
    -mcpu=cortex-m0plus
    -mthumb
    -T${PY32_LD_SCRIPT}
    -nostdlib
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/py32vox.map
)

target_link_libraries(py32vox.elf PRIVATE gcc)

set_target_properties(py32vox.elf PROPERTIES
    LINK_DEPENDS "${PY32_LD_SCRIPT}"
)

add_custom_command(TARGET py32vox.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:py32vox.elf> ${CMAKE_CURRENT_BINARY_DIR}/py32vox.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:py32vox.elf> ${CMAKE_CURRENT_BINARY_DIR}/py32vox.hex
    COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:py32vox.elf>
    COMMENT "Generating py32vox.bin and py32vox.hex"
)

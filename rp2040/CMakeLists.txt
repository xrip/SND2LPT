# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
enable_language(CXX) # The Pico SDK needs it.
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

option(SND2LPT_RP2040_PWM "Use stereo PWM instead of I2S" OFF)
option(SND2LPT_ROLAND "Build the dedicated MT-32 and CM-32L firmware" OFF)

add_executable(SND2LPT rp2040_hal.c rp2040_lpt_flash.c)
set_source_files_properties(rp2040_hal.c rp2040_lpt_flash.c PROPERTIES COMPILE_OPTIONS "-O2;-Wall;-Wextra;-Werror")
target_include_directories(SND2LPT PRIVATE . ../py32)
pico_generate_pio_header(SND2LPT ${CMAKE_CURRENT_LIST_DIR}/snd2lpt.pio)
target_link_libraries(SND2LPT PRIVATE pico_stdlib hardware_dma hardware_flash hardware_pio hardware_watchdog)
if(SND2LPT_RP2040_PWM)
    target_link_libraries(SND2LPT PRIVATE hardware_pwm)
    target_compile_definitions(SND2LPT PRIVATE SND2LPT_RP2040_PWM=1)
    set(suffix PW)
else()
    target_compile_definitions(SND2LPT PRIVATE SND2LPT_RP2040_PWM=0)
    set(suffix "")
endif()

pico_set_binary_type(SND2LPT copy_to_ram)
# The updater checks the physical flash capacity before it writes a bank.
pico_override_flash_size(SND2LPT 4194304)
pico_add_linker_script_override_path(SND2LPT ${CMAKE_CURRENT_SOURCE_DIR} FILES section_extra_post_scratch.incl)

if(SND2LPT_ROLAND)
    set_target_properties(SND2LPT PROPERTIES OUTPUT_NAME "RP32LA${suffix}")
    include(roland/firmware.cmake)
else()
    set_target_properties(SND2LPT PROPERTIES OUTPUT_NAME "RP2040${suffix}")
    target_compile_definitions(SND2LPT PRIVATE SND2LPT_OPL3=1)
    include(gm.cmake)

    set(FIRMWARE_SOURCES
        main.c
        rp2040_devices.c
        ../py32/square_synth.c
        ../py32/ay_synth.c
        ../py32/sid_synth.c
        midi_gm.c
        ../py32/opl2_fast.c
    )
    set_source_files_properties(${FIRMWARE_SOURCES} PROPERTIES COMPILE_OPTIONS "-O2;-Wall;-Wextra;-Werror")

    target_sources(SND2LPT PRIVATE
        ${FIRMWARE_SOURCES}
        ../py32/cms_kernel_m0.S
        ../py32/ay_kernel_m0.S
        ../py32/sid_kernel_m0.S
        ../py32/opl2_kernels_m0.S
    )

    # 12 MHz x 128 / 5 / 2 = 153.6 MHz = 1600 x 96 kHz. The audio clock then needs no fractional divider.
    target_compile_definitions(SND2LPT PRIVATE
        SYS_CLK_HZ=153600000
        PLL_SYS_VCO_FREQ_HZ=1536000000
        PLL_SYS_POSTDIV1=5
        PLL_SYS_POSTDIV2=2
        SYS_CLK_VREG_VOLTAGE_AUTO_ADJUST=1
        SYS_CLK_VREG_VOLTAGE_MIN=VREG_VOLTAGE_1_15
    )

    # Run from RAM. The SDK script does not know the .ramfunc sections of the shared kernels.
    set(RAM_TEXT section_copy_to_ram_text.incl)
    file(READ ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/${RAM_TEXT} LD_TEXT)
    string(REPLACE "*(.text*)" "*(.text* .ramfunc*)" LD_TEXT "${LD_TEXT}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ld/${RAM_TEXT} "${LD_TEXT}")
    pico_add_linker_script_override_path(SND2LPT ${CMAKE_CURRENT_BINARY_DIR}/ld FILES ${RAM_TEXT})
endif()

# The UF2 includes the bank. A short BIN update preserves it.
pico_add_map_output(SND2LPT)
pico_add_uf2_output(SND2LPT)
get_target_property(name SND2LPT OUTPUT_NAME)
add_custom_command(TARGET SND2LPT POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary -R .sample_bank $<TARGET_FILE:SND2LPT> ${name}.bin
    BYPRODUCTS ${name}.bin VERBATIM)

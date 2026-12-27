# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
include(FetchContent)
FetchContent_Declare(embedded_midi_synth
    GIT_REPOSITORY https://github.com/xrip/embedded-midi-synth.git
    GIT_TAG ce62eab9547577fa3d795e14231cee9468fff0a6
)
FetchContent_MakeAvailable(embedded_midi_synth)
set(synth ${embedded_midi_synth_SOURCE_DIR})
set(gm_rate 24000)

set(SND2LPT_GM_DLS "$ENV{SystemRoot}/System32/drivers/gm.dls" CACHE FILEPATH "Local General MIDI DLS bank")
if(NOT EXISTS "${SND2LPT_GM_DLS}")
    message(FATAL_ERROR "Set SND2LPT_GM_DLS to a local GM.DLS file")
endif()
find_program(SND2LPT_HOST_CC NAMES gcc clang REQUIRED NO_CMAKE_FIND_ROOT_PATH)
set(packer "${CMAKE_CURRENT_BINARY_DIR}/dls_pack")
if(CMAKE_HOST_WIN32)
    string(APPEND packer ".exe")
endif()
set(bank "${CMAKE_CURRENT_BINARY_DIR}/gm_bank.bin")
add_custom_command(OUTPUT "${packer}"
    COMMAND "${SND2LPT_HOST_CC}" -O2 "${synth}/tools/dls_pack.c" -o "${packer}" -lm
    DEPENDS "${synth}/tools/dls_pack.c" "${synth}/tools/dls_parse.c.inl" "${synth}/gm_bank.h"
    VERBATIM)
add_custom_command(OUTPUT "${bank}"
    COMMAND "${packer}" "${SND2LPT_GM_DLS}" "${bank}" ${gm_rate}
    DEPENDS "${packer}" "${SND2LPT_GM_DLS}"
    VERBATIM)
set_source_files_properties(gm_bank.S PROPERTIES OBJECT_DEPENDS "${bank}" COMPILE_DEFINITIONS "GM_BANK_FILE=\"${bank}\"")
target_sources(SND2LPT PRIVATE gm_bank.S)
target_include_directories(SND2LPT PRIVATE "${synth}")
set_source_files_properties(midi_gm.c PROPERTIES COMPILE_DEFINITIONS "SOUND_FREQUENCY=${gm_rate}")
target_compile_definitions(SND2LPT PRIVATE SND2LPT_MIDI_GM=1 PICO_TARGET_NAME="SND2LPT")
pico_override_flash_size(SND2LPT 4194304)

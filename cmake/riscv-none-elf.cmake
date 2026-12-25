# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(RISCV_GCC riscv-none-elf-gcc REQUIRED)
find_program(CMAKE_OBJCOPY riscv-none-elf-objcopy REQUIRED)
find_program(CMAKE_SIZE riscv-none-elf-size REQUIRED)

set(CMAKE_C_COMPILER "${RISCV_GCC}")
set(CMAKE_ASM_COMPILER "${RISCV_GCC}")

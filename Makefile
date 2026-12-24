CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE    := arm-none-eabi-size

# Set BENCH=1 to enable UART1 (PA2/PA3) interactive menu, synth benchmark, and demo tones.
# Keep BENCH=0 (default) for real PC LPT connection so PA2/PA3 remain pure D2/D3 inputs.
BENCH ?= 0

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/py32vox

CFLAGS := -mcpu=cortex-m0plus -mthumb -O2 -std=c11 \
          -ffreestanding -ffunction-sections -fdata-sections \
          -Wall -Wextra -Werror \
          -Ipy32 \
          -DPY32VOX_BENCH=$(BENCH)

ASFLAGS := -mcpu=cortex-m0plus -mthumb

LDFLAGS := -mcpu=cortex-m0plus -mthumb -Tpy32/py32f003f18.ld \
           -nostdlib -Wl,--gc-sections -Wl,-Map=$(TARGET).map

OBJS := $(BUILD_DIR)/main.o \
        $(BUILD_DIR)/py32vox_hal.o \
        $(BUILD_DIR)/py32vox_devices.o \
        $(BUILD_DIR)/square_synth.o \
        $(BUILD_DIR)/opl2_fast.o \
        $(BUILD_DIR)/opl2_kernels_m0.o

ifeq ($(OS),Windows_NT)
MKDIR_P = if not exist $(subst /,\,$(1)) mkdir $(subst /,\,$(1))
RM_RF   = if exist $(subst /,\,$(1)) rmdir /s /q $(subst /,\,$(1))
else
MKDIR_P = mkdir -p $(1)
RM_RF   = rm -rf $(1)
endif

.PHONY: all clean

all: $(TARGET).elf $(TARGET).bin $(TARGET).hex
	$(SIZE) -A $(TARGET).elf

$(BUILD_DIR):
	$(call MKDIR_P,$(BUILD_DIR))

$(BUILD_DIR)/main.o: py32/main.c py32/py32f003_regs.h py32/py32vox_config.h py32/py32vox_hal.h py32/py32vox_devices.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/py32vox_hal.o: py32/py32vox_hal.c py32/py32f003_regs.h py32/py32vox_config.h py32/py32vox_hal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/py32vox_devices.o: py32/py32vox_devices.c py32/py32vox_devices.h py32/py32vox_hal.h py32/square_synth.h py32/opl2_fast.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/square_synth.o: py32/square_synth.c py32/square_synth.h py32/py32vox_config.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/opl2_fast.o: py32/opl2_fast.c py32/opl2_fast.h py32/py32vox_config.h py32/wf_rom.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/opl2_kernels_m0.o: py32/opl2_kernels_m0.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) py32/py32f003f18.ld
	$(CC) $(OBJS) $(LDFLAGS) -lgcc -o $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

clean:
	$(call RM_RF,$(BUILD_DIR))

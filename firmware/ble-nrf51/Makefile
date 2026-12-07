PROJECT_NAME := hhkb_ble_4slot
SDK_ROOT     ?= /tmp/nrf51_sdk_10

CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE    := arm-none-eabi-size

BUILD_DIR := _build
LINKER_SCRIPT := nrf51822_s110_v8.ld

C_SOURCE_FILES := \
  src/main.c \
  src/slot_manager.c \
  src/at_parser.c \
  $(SDK_ROOT)/components/libraries/util/app_error.c \
  $(SDK_ROOT)/components/libraries/util/nrf_assert.c \
  $(SDK_ROOT)/components/libraries/timer/app_timer.c \
  $(SDK_ROOT)/components/drivers_nrf/delay/nrf_delay.c \
  $(SDK_ROOT)/components/drivers_nrf/hal/nrf_adc.c \
  $(SDK_ROOT)/components/drivers_nrf/pstorage/pstorage.c \
  $(SDK_ROOT)/components/ble/common/ble_advdata.c \
  $(SDK_ROOT)/components/ble/common/ble_conn_params.c \
  $(SDK_ROOT)/components/ble/common/ble_srv_common.c \
  $(SDK_ROOT)/components/ble/ble_services/ble_bas/ble_bas.c \
  $(SDK_ROOT)/components/ble/ble_services/ble_dis/ble_dis.c \
  $(SDK_ROOT)/components/ble/ble_services/ble_hids/ble_hids.c \
  $(SDK_ROOT)/components/ble/ble_services/ble_dfu/ble_dfu.c \
  $(SDK_ROOT)/components/ble/ble_services/ble_nus/ble_nus.c \
  $(SDK_ROOT)/components/ble/device_manager/device_manager_peripheral.c \
  $(SDK_ROOT)/components/libraries/bootloader_dfu/dfu_app_handler.c \
  $(SDK_ROOT)/components/libraries/bootloader_dfu/bootloader_util.c \
  $(SDK_ROOT)/components/softdevice/common/softdevice_handler/softdevice_handler.c \
  $(SDK_ROOT)/components/toolchain/system_nrf51.c

ASM_SOURCE_FILES := \
  $(SDK_ROOT)/components/toolchain/gcc/gcc_startup_nrf51.s

INC_PATHS := \
  -Isrc \
  -Iconfig \
  -I$(SDK_ROOT)/components/device \
  -I$(SDK_ROOT)/components/toolchain \
  -I$(SDK_ROOT)/components/toolchain/gcc \
  -I$(SDK_ROOT)/components/softdevice/s110/headers \
  -I$(SDK_ROOT)/components/softdevice/common/softdevice_handler \
  -I$(SDK_ROOT)/components/drivers_nrf/hal \
  -I$(SDK_ROOT)/components/drivers_nrf/delay \
  -I$(SDK_ROOT)/components/drivers_nrf/pstorage \
  -I$(SDK_ROOT)/components/drivers_nrf/common \
  -I$(SDK_ROOT)/components/drivers_nrf/config \
  -I$(SDK_ROOT)/components/libraries/util \
  -I$(SDK_ROOT)/components/libraries/trace \
  -I$(SDK_ROOT)/components/libraries/timer \
  -I$(SDK_ROOT)/components/libraries/bootloader_dfu \
  -I$(SDK_ROOT)/components/ble/common \
  -I$(SDK_ROOT)/components/ble/ble_services/ble_bas \
  -I$(SDK_ROOT)/components/ble/ble_services/ble_dis \
  -I$(SDK_ROOT)/components/ble/ble_services/ble_hids \
  -I$(SDK_ROOT)/components/ble/ble_services/ble_dfu \
  -I$(SDK_ROOT)/components/ble/ble_services/ble_nus \
  -I$(SDK_ROOT)/components/ble/device_manager

CFLAGS := \
  -DNRF51 -DS110 -DSOFTDEVICE_PRESENT -DBLE_STACK_SUPPORT_REQD -DSWI_DISABLE0 -DBLE_DFU_APP_SUPPORT \
  -mcpu=cortex-m0 -mthumb -mabi=aapcs --std=gnu99 -mfloat-abi=soft \
  -Os -Wall -Wno-unused-function -ffunction-sections -fdata-sections -fno-strict-aliasing -fno-builtin --short-enums

ASMFLAGS := \
  -x assembler-with-cpp -DNRF51 -DS110 -DSOFTDEVICE_PRESENT -DBLE_STACK_SUPPORT_REQD -DSWI_DISABLE0 \
  -mcpu=cortex-m0 -mthumb -mabi=aapcs

LDFLAGS := \
  -mthumb -mabi=aapcs -mcpu=cortex-m0 \
  -L$(SDK_ROOT)/components/toolchain/gcc -T$(LINKER_SCRIPT) \
  -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(PROJECT_NAME).map \
  --specs=nano.specs -lc -lnosys

C_OBJS   := $(addprefix $(BUILD_DIR)/, $(notdir $(C_SOURCE_FILES:.c=.o)))
ASM_OBJS := $(addprefix $(BUILD_DIR)/, $(notdir $(ASM_SOURCE_FILES:.s=.o)))
OBJS     := $(C_OBJS) $(ASM_OBJS)

vpath %.c $(sort $(dir $(C_SOURCE_FILES)))
vpath %.s $(sort $(dir $(ASM_SOURCE_FILES)))

.PHONY: all clean

all: $(BUILD_DIR)/$(PROJECT_NAME).bin $(BUILD_DIR)/$(PROJECT_NAME).hex
	$(SIZE) $(BUILD_DIR)/$(PROJECT_NAME).elf

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INC_PATHS) -c -o $@ $<

$(BUILD_DIR)/%.o: %.s | $(BUILD_DIR)
	$(CC) $(ASMFLAGS) $(INC_PATHS) -c -o $@ $<

$(BUILD_DIR)/$(PROJECT_NAME).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) -o $@

$(BUILD_DIR)/$(PROJECT_NAME).bin: $(BUILD_DIR)/$(PROJECT_NAME).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD_DIR)/$(PROJECT_NAME).hex: $(BUILD_DIR)/$(PROJECT_NAME).elf
	$(OBJCOPY) -O ihex $< $@

clean:
	rm -rf $(BUILD_DIR)

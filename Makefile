MAKEFLAGS += -rR --no-print-directory
JOBS ?= $(shell nproc 2>/dev/null || echo 1)
ifeq ($(findstring -j,$(MAKEFLAGS)),)
MAKEFLAGS += -j$(JOBS)
endif
.SUFFIXES:
.DELETE_ON_ERROR:
ifeq ($(V),1)
Q   :=
msg  = @:
else
Q   := @
msg  = @printf '  %-5s %s\n' $(1) $(2)
endif
CROSS   ?=
CC      := $(CROSS)gcc
LD      := $(CROSS)ld
OBJCOPY := $(CROSS)objcopy
NASM    := nasm
QEMU    := qemu-system-x86_64
BUILD   := build
IMG     := $(BUILD)/polaris.img
STAGE1  := $(BUILD)/boot/stage1.bin
STAGE2  := $(BUILD)/boot/stage2.bin
KELF    := $(BUILD)/kernel.elf
KBIN    := $(BUILD)/kernel.bin
FLAGS   := $(BUILD)/.flags
KERNEL_LBA  := 5
KERNEL_MAX  := 131072          
IMG_SECTORS := 2048            
CFLAGS := -std=gnu11 -O2 -g -pipe -Wall -Wextra \
          -ffreestanding -fno-stack-protector -fno-stack-clash-protection \
          -fcf-protection=none -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
          -mno-red-zone -mcmodel=kernel -mno-sse -mno-sse2 -mno-mmx -mno-80387 \
          -Iinclude -MMD -MP $(CFLAGS_EXTRA)
NASMFLAGS_BIN := -f bin
NASMFLAGS_ELF := -f elf64 -g -F dwarf
LDFLAGS := -T misc/linker_x86_64.ld -nostdlib -z max-page-size=0x1000 -z noexecstack
KC   := $(wildcard kernel/*.c kernel/*/*.c kernel/*/*/*.c lib/*.c)
KASM := $(wildcard kernel/*.asm kernel/*/*.asm kernel/*/*/*.asm)
KOBJ := $(KC:%.c=$(BUILD)/%.o) $(KASM:%.asm=$(BUILD)/%.o)
IMG_DEPS := $(STAGE1) $(STAGE2)
ifneq ($(wildcard kernel/main.c),)
IMG_DEPS += $(KBIN)
endif
SMP  ?= 2
MEM  ?= 256M
ifeq ($(KVM),1)
ACCEL := -accel kvm -accel tcg
else
ACCEL := -accel tcg
endif
QEMU_FLAGS := $(ACCEL) -drive format=raw,file=$(IMG) -m $(MEM) -smp $(SMP) \
              -boot menu=off -debugcon stdio -no-reboot -no-shutdown
.PHONY: all run run-nogui debug clean FORCE
all: $(IMG)
$(FLAGS): FORCE
	$(Q)mkdir -p $(@D)
	$(Q)echo '$(CC) $(CFLAGS) | $(NASM) $(NASMFLAGS_BIN) $(NASMFLAGS_ELF) | $(LD) $(LDFLAGS)' | cmp -s - $@ || \
	    echo '$(CC) $(CFLAGS) | $(NASM) $(NASMFLAGS_BIN) $(NASMFLAGS_ELF) | $(LD) $(LDFLAGS)' > $@
FORCE:
$(STAGE1): boot/stage1.asm $(FLAGS)
	$(call msg,NASM,$<)
	$(Q)mkdir -p $(@D)
	$(Q)$(NASM) $(NASMFLAGS_BIN) $< -o $@
	$(Q)test $$(stat -c %s $@) -eq 512 || { echo "stage1 must be exactly 512 bytes"; exit 1; }
$(STAGE2): boot/stage2.asm $(FLAGS)
	$(call msg,NASM,$<)
	$(Q)mkdir -p $(@D)
	$(Q)$(NASM) $(NASMFLAGS_BIN) $< -o $@
	$(Q)test $$(stat -c %s $@) -eq 2048 || { echo "stage2 must be exactly 2048 bytes"; exit 1; }
$(BUILD)/%.o: %.c $(FLAGS)
	$(call msg,CC,$<)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.asm $(FLAGS)
	$(call msg,NASM,$<)
	$(Q)mkdir -p $(@D)
	$(Q)$(NASM) $(NASMFLAGS_ELF) $< -o $@
$(KELF): $(KOBJ) misc/linker_x86_64.ld $(FLAGS)
	$(call msg,LD,$@)
	$(Q)$(LD) $(LDFLAGS) $(KOBJ) -o $@
$(KBIN): $(KELF)
	$(call msg,BIN,$@)
	$(Q)$(OBJCOPY) -O binary $< $@
	$(Q)test $$(stat -c %s $@) -le $(KERNEL_MAX) || { echo "kernel.bin too big for stage2 (max $(KERNEL_MAX))"; exit 1; }
$(IMG): $(IMG_DEPS)
	$(call msg,IMG,$@)
	$(Q)mkdir -p $(@D)
	$(Q)test -f $@ || dd if=/dev/zero of=$@ bs=512 count=$(IMG_SECTORS) status=none
	$(Q)dd if=$(STAGE1) of=$@ conv=notrunc status=none
	$(Q)dd if=$(STAGE2) of=$@ bs=512 seek=1 conv=notrunc status=none
ifneq ($(wildcard kernel/main.c),)
	$(Q)dd if=$(KBIN) of=$@ bs=512 seek=$(KERNEL_LBA) conv=notrunc status=none
endif
run: $(IMG)
	$(Q)command -v $(QEMU) >/dev/null || { echo "$(QEMU) not found: install qemu-system-x86"; exit 1; }
	$(Q)$(QEMU) $(QEMU_FLAGS)
run-nogui: $(IMG)
	$(Q)command -v $(QEMU) >/dev/null || { echo "$(QEMU) not found: install qemu-system-x86"; exit 1; }
	$(Q)$(QEMU) $(QEMU_FLAGS) -display none
debug: $(IMG)
	$(Q)$(QEMU) $(QEMU_FLAGS) -s -S -d int,cpu_reset -D $(BUILD)/qemu.log
clean:
	$(Q)rm -rf $(BUILD)
-include $(KOBJ:.o=.d)

OUT ?= build
ELF_PREFIX ?= riscv64-unknown-elf-
LINUX_PREFIX ?= riscv64-unknown-linux-gnu-
CFLAGS := -O2 -Wall -Wextra -Werror

.PHONY: bare bank-probe linux-worker
bare: $(OUT)/v80-bare.bin
bank-probe: $(OUT)/v80-banks.bin
linux-worker: $(OUT)/v80-worker

$(OUT):
	mkdir -p $@

$(OUT)/v80-bare.elf: start.S worker.c bare.ld | $(OUT)
	$(ELF_PREFIX)gcc $(CFLAGS) -march=rv64imac_zicsr_zicntr -mabi=lp64 -mcmodel=medany \
		-ffreestanding -fno-builtin -nostdlib -nostartfiles -Wl,--no-relax,-T,bare.ld \
		start.S worker.c -o $@

$(OUT)/v80-bare.bin: $(OUT)/v80-bare.elf
	$(ELF_PREFIX)objcopy -O binary $< $@

$(OUT)/v80-banks.bin: ../sim/banks.S bare.ld | $(OUT)
	$(ELF_PREFIX)gcc -march=rv64imac_zicsr -mabi=lp64 -nostdlib -nostartfiles -Wl,-T,bare.ld \
		$< -o $(OUT)/v80-banks.elf
	$(ELF_PREFIX)objcopy -O binary $(OUT)/v80-banks.elf $@

$(OUT)/v80-worker: worker.c | $(OUT)
	$(LINUX_PREFIX)gcc $(CFLAGS) -static $< -o $@

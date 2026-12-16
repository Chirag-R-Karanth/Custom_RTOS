ELF = build/demo.elf
FLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=softfp -mfpu=fpv4-sp-d16 -ffreestanding -nostdlib -Os -g -Wall -Wextra -Werror
QEMU = qemu-system-arm -M netduinoplus2 -display none -monitor none -serial null -serial stdio -icount shift=3 -kernel $(ELF)

$(ELF): kernel.c demo.c port.S kernel.h stm32.ld
	mkdir -p build
	arm-none-eabi-gcc $(FLAGS) -T stm32.ld kernel.c demo.c port.S -o $@

.PHONY: run test flash
run: $(ELF)
	$(QEMU)

test: $(ELF)
	@timeout 2s $(QEMU) >build/serial.log || test $$? = 124
	cat build/serial.log
	grep -q '^PASS FP' build/serial.log
	grep -q '^PASS IPC' build/serial.log
	grep -q '^PASS timed events' build/serial.log
	grep -q '^PASS timed IPC' build/serial.log
	grep -q '^PASS preemption' build/serial.log
	! grep -q FAIL build/serial.log

flash: $(ELF)
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c "program $(ELF) verify reset exit"

.PHONY: check
check: test traces mpu
	$(MAKE) ELF=build/canary.elf FLAGS="$(FLAGS) -DTEST_CANARY" build/canary.elf
	$(MAKE) ELF=build/fault.elf FLAGS="$(FLAGS) -DTEST_FAULT" build/fault.elf
	@timeout 2s $(subst $(ELF),build/canary.elf,$(QEMU)) >build/canary.log || test $$? = 124
	grep 'STACK overflow' build/canary.log
	@timeout 2s $(subst $(ELF),build/fault.elf,$(QEMU)) >build/fault.log || test $$? = 124
	grep 'HardFault CFSR=.* PC=.* LR=' build/fault.log

.PHONY: traces dashboard
traces:
	$(MAKE) ELF=build/on.elf FLAGS="$(FLAGS) -DTRACE" build/on.elf
	$(MAKE) ELF=build/off.elf FLAGS="$(FLAGS) -DTRACE -DNO_PI" build/off.elf
	python3 dashboard.py --test

dashboard: traces
	python3 dashboard.py

.PHONY: mpu
mpu:
	$(MAKE) ELF=build/mpu.elf FLAGS="$(FLAGS) -DTEST_MPU" build/mpu.elf
	@timeout 2s $(subst $(ELF),build/mpu.elf,$(QEMU)) >build/mpu.log || test $$? = 124
	grep 'HardFault CFSR=00000082' build/mpu.log

FREERTOS = build/FreeRTOS
PORT = $(FREERTOS)/portable/GCC/ARM_CM4F
LIBC_FLAGS ?= --specs=picolibc.specs
BENCH_FLAGS = $(FLAGS) -DBENCH -T stm32.ld -ffunction-sections -Wl,--gc-sections

.PHONY: benchmarks bench-test
benchmarks:
	mkdir -p build
	test -d $(FREERTOS) || git clone --depth 1 --branch V11.1.0 https://github.com/FreeRTOS/FreeRTOS-Kernel.git $(FREERTOS)
	test "$$(git -C $(FREERTOS) rev-parse HEAD)" = dbf70559b27d39c1fdb68dfb9a32140b6a6777a0
	arm-none-eabi-gcc $(BENCH_FLAGS) kernel.c demo.c port.S benchmark.c -o build/custom.elf
	arm-none-eabi-gcc $(BENCH_FLAGS) $(LIBC_FLAGS) -DFREERTOS -I. -I$(FREERTOS)/include -I$(PORT) \
		demo.c port.S benchmark.c $(FREERTOS)/tasks.c $(FREERTOS)/list.c $(PORT)/port.c \
		$(FREERTOS)/portable/MemMang/heap_1.c -lc -lgcc -o build/freertos.elf
	arm-none-eabi-size build/custom.elf build/freertos.elf

bench-test: benchmarks
	@timeout 2s $(subst $(ELF),build/custom.elf,$(QEMU)) >build/custom.log || test $$? = 124
	@timeout 2s $(subst $(ELF),build/freertos.elf,$(QEMU)) >build/freertos.log || test $$? = 124
	grep 'PASS 1000 handoffs' build/custom.log
	grep 'PASS 1000 handoffs' build/freertos.log

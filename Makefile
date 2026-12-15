ELF = build/demo.elf
FLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -ffreestanding -nostdlib -Os -g -Wall -Wextra -Werror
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
	grep -q '^PASS IPC' build/serial.log
	grep -q '^PASS preemption' build/serial.log
	! grep -q FAIL build/serial.log

flash: $(ELF)
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c "program $(ELF) verify reset exit"

.PHONY: check
check: test traces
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

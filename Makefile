# GNU build (bfin-elf). CCES users: see README.md, "Build with CCES".
#   make                         the plain test (hangs)
#   make HANG_CURE=1             the device CPLBs as I/O device space
#   make CSYNC_CURE=1            one CSYNC behind the kernel's loop
#   make TARGET=1 / TARGET=2     the Q31 values point at SMC bank 0 / OTP
#   make WORK_BASE=0x08040000    table and breadcrumbs in L2 instead of DDR
# CROSS names the toolchain's prefix (default bfin-elf-). With only bfin-elf-g++ at hand: make CC=bfin-elf-g++ CLANG=c++
CROSS     ?= bfin-elf-
CC        ?= $(CROSS)gcc
HANG_CURE ?= 0
CSYNC_CURE?= 0
TARGET    ?= 0
CLANG     ?= c
CPPLANG   ?= $(if $(filter c++,$(CLANG)),c++,assembler-with-cpp)
DEFS      = $(if $(LED_PORT),-DLED_PORT=$(LED_PORT) -DLED_PIN=$(LED_PIN)) -DHANG_CURE=$(HANG_CURE) -DCSYNC_CURE=$(CSYNC_CURE) -DTARGET=$(TARGET) $(if $(WORK_BASE),-DWORK_BASE=$(WORK_BASE)u) $(EXTRA)
NAME      = bf707-spec-h$(HANG_CURE)-c$(CSYNC_CURE)-t$(TARGET)$(if $(LED_PORT),-led)
CFLAGS    = -mcpu=bf707-any -O2 -ffreestanding -fno-builtin -nostdlib $(DEFS)

all: build/$(NAME).elf

build/$(NAME).elf: src/main.c src/kernel.S src/isr.S src/regs.h gcc/crt0.S gcc/bf707.ld
	mkdir -p build
	$(CC) $(CFLAGS) -x $(CLANG) $(if $(filter c++,$(CLANG)),-fno-exceptions -fno-rtti) -S src/main.c -o build/main-$(NAME).s
	$(CC) $(DEFS) -E -P -x $(CPPLANG) src/kernel.S -o build/kernel-$(NAME).s
	$(CC) $(DEFS) -E -P -x $(CPPLANG) src/isr.S -o build/isr-$(NAME).s
	$(CC) $(DEFS) -E -P -x $(CPPLANG) gcc/crt0.S -o build/crt0-$(NAME).s
	for f in main kernel isr crt0; do $(CROSS)as -mcpu=bf707 build/$$f-$(NAME).s -o build/$$f-$(NAME).o || exit 1; done
	$(CROSS)ld -T gcc/bf707.ld build/crt0-$(NAME).o build/main-$(NAME).o build/kernel-$(NAME).o build/isr-$(NAME).o -o $@
	$(CROSS)objdump -d $@ > build/$(NAME).lst

clean:
	rm -rf build

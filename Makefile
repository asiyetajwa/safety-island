# make            Linux build (gcc), into build/linux
# make qnx        QNX 8.0 build (qcc, x86_64), into build/qnx; needs the SDP environment (source qnxsdp-env.sh)
BINS = island-safety island-rich island-fault island-stat island-watchdog island-budget
CFLAGS = -O2 -Wall -Wextra -std=gnu11

linux: $(addprefix build/linux/,$(BINS))
build/linux/island-%: src/%.c src/island.h
	@mkdir -p build/linux
	gcc $(CFLAGS) -o $@ $< -lpthread -lm -lrt

qnx: $(addprefix build/qnx/,$(BINS))
build/qnx/island-%: src/%.c src/island.h
	@mkdir -p build/qnx
	qcc -Vgcc_ntox86_64 $(CFLAGS) -o $@ $< -lm

clean:
	rm -rf build
.PHONY: linux qnx clean

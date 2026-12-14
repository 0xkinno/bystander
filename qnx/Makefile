# Builds Bystander's QNX 8.0 programs with qcc from the SDP.
#   make -C qnx            x86_64 (QEMU)
#   make -C qnx ARCH=aarch64le
# SPDX-License-Identifier: Apache-2.0
ARCH ?= x86_64
CC = qcc -Vgcc_nto$(ARCH)
CFLAGS = -std=gnu11 -O2 -g -Wall -Wextra -Werror -D_QNX_SOURCE -I../core/include -Icommon
OUT = build/$(ARCH)
CORE = $(wildcard ../core/src/*.c)
PROGRAMS = ecalld modemd gnssd rcmsim ecallctl ivisim bxhold

all: $(addprefix $(OUT)/,$(PROGRAMS))

$(OUT)/ecalld: ecalld/ecalld.c common/rm.c $(filter-out ../core/src/lab.c,$(CORE)) | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@ -lham -lsecpol -lm

$(OUT)/modemd: modemd/modemd.c common/rm.c | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@ -lham -lsecpol -lsocket

$(OUT)/gnssd: gnssd/gnssd.c common/rm.c | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@ -lsecpol

$(OUT)/rcmsim: rcmsim/rcmsim.c common/rm.c ../core/src/codec.c | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@ -lsecpol -lm

$(OUT)/ecallctl: ecallctl/ecallctl.c | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@

$(OUT)/ivisim: ivisim/ivisim.c $(filter-out ../core/src/lab.c,$(CORE)) | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@ -lm

$(OUT)/bxhold: tools/bxhold.c | $(OUT)
	$(CC) $(CFLAGS) $^ -o $@

$(OUT):
	mkdir -p $(OUT)

clean:
	rm -rf build

.PHONY: all clean

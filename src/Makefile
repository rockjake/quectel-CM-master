ifneq ($(CROSS_COMPILE),)
CROSS-COMPILE:=$(CROSS_COMPILE)
endif
#CROSS-COMPILE:=/workspace/buildroot/buildroot-qemu_mips_malta_defconfig/output/host/usr/bin/mips-buildroot-linux-uclibc-
#CROSS-COMPILE:=/workspace/buildroot/buildroot-qemu_arm_vexpress_defconfig/output/host/usr/bin/arm-buildroot-linux-uclibcgnueabi-
#CROSS-COMPILE:=/workspace/buildroot-git/qemu_mips64_malta/output/host/usr/bin/mips-gnu-linux-
ifeq ($(CC),cc)
CC:=$(CROSS-COMPILE)gcc
endif
LD:=$(CROSS-COMPILE)ld

QL_CM_SRC=QmiWwanCM.c GobiNetCM.c main.c QCQMUX.c QMIThread.c util.c qmap_bridge_mode.c mbim-cm.c device.c
QL_CM_SRC+=atc.c atchannel.c at_tok.c
#QL_CM_SRC+=qrtr.c rmnetctl.c
QL_CM_DHCP=udhcpc.c

CFLAGS += -Wall -Wextra -Werror -O1 #-s
LDFLAGS += -lpthread -ldl -lrt

QL_CM_HEADERS := $(wildcard *.h)

.PHONY: all release debug test qmi-proxy mbim-proxy qrtr-proxy atc-proxy clean

all: release qrtr-proxy

release: quectel-CM qmi-proxy mbim-proxy atc-proxy

quectel-CM: $(QL_CM_SRC) $(QL_CM_DHCP) $(QL_CM_HEADERS)
	$(CC) $(CFLAGS) $(QL_CM_SRC) $(QL_CM_DHCP) -o $@ $(LDFLAGS)

debug: clean
	$(CC) $(CFLAGS) -g -DCM_DEBUG $(QL_CM_SRC) $(QL_CM_DHCP) -o quectel-CM $(LDFLAGS)

test: proxy-stream-test
	./proxy-stream-test

proxy-stream-test: proxy_stream_test.c proxy_stream.c proxy_stream.h
	$(CC) $(CFLAGS) proxy_stream_test.c proxy_stream.c -o $@

qmi-proxy: quectel-qmi-proxy

quectel-qmi-proxy: quectel-qmi-proxy.c proxy_stream.c proxy_stream.h
	$(CC) $(CFLAGS) quectel-qmi-proxy.c proxy_stream.c -o $@ $(LDFLAGS)

mbim-proxy: quectel-mbim-proxy

quectel-mbim-proxy: quectel-mbim-proxy.c proxy_stream.c proxy_stream.h
	$(CC) $(CFLAGS) quectel-mbim-proxy.c proxy_stream.c -o $@ $(LDFLAGS)

qrtr-proxy: quectel-qrtr-proxy

quectel-qrtr-proxy: quectel-qrtr-proxy.c proxy_stream.c proxy_stream.h
	$(CC) $(CFLAGS) quectel-qrtr-proxy.c proxy_stream.c -o $@ $(LDFLAGS)

atc-proxy: quectel-atc-proxy

quectel-atc-proxy: quectel-atc-proxy.c atchannel.c at_tok.c util.c proxy_peer.c proxy_queue.c proxy_stream.c $(QL_CM_HEADERS)
	$(CC) $(CFLAGS) quectel-atc-proxy.c atchannel.c at_tok.c util.c proxy_peer.c proxy_queue.c proxy_stream.c -o $@ $(LDFLAGS)

clean:
	$(RM) *.o quectel-CM quectel-qmi-proxy quectel-mbim-proxy quectel-atc-proxy quectel-qrtr-proxy proxy-stream-test

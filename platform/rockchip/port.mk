MPP_INCLUDE ?= /usr/include/rockchip
MPP ?= $(if $(and $(wildcard $(MPP_INCLUDE)/rk_mpi.h),$(wildcard /usr/include/rga/im2d.h)),1,0)
ifneq ($(filter-out 0 1,$(MPP)),)
$(error MPP must be 0 or 1)
endif
RAW_SRC := platform/rockchip/input.c
ifeq ($(MPP),1)
HAS_AVC := 1
CODEC_LABEL := MPP
HAS_DMA := 1
HAS_EDID := 1
CODECS_SRC := platform/rockchip/codecs.c
CODEC_OBJS := build/mpp.o build/rga.o
CODEC_LIBS := -lrga -lrockchip_mpp
build/mpp.o build/rga.o: build/%.o: platform/rockchip/%.c FORCE | build
	$(CC) $(CPPFLAGS) -isystem $(MPP_INCLUDE) $(CFLAGS) -Wno-pedantic -pthread -DWITH_H264=$(H264) -c $< -o $@
endif

ifeq ($(MPP),1)
ifneq ($(H264),0)
ifneq ($(HDMI),0)
.PHONY: test-h264 test-pair
test-pair: build/test-h264
	./build/test-h264 build/pair.h264 build/pair.mjpg
test-h264: build/test-h264
	./build/test-h264 build/pattern.h264
build/test-h264: tests/avc.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -pthread -o $@
endif
endif
endif

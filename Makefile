CC ?= cc
AR ?= ar
CPPFLAGS += -Iinclude
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror -MMD -MP
.PHONY: all test clean
BOARD ?= opi5
KVM_REFRESH ?=
HDMI ?= 1
UVC ?= 1
USB ?= 1
HTTP ?= 1
KVM_PORT ?= 80
KVM_AUTH ?= 0
KVM_AUTH_FILE ?= $(HOME)/.config/opi-kvm/htdigest
MPP_INCLUDE ?= /usr/include/rockchip
MPP ?= $(if $(and $(filter opi5,$(BOARD)),$(wildcard $(MPP_INCLUDE)/rk_mpi.h),$(wildcard /usr/include/rga/im2d.h)),1,0)
H264 ?= $(if $(filter 11,$(HDMI)$(MPP)),1,0)
ifeq ($(H264),1)
ifneq ($(HDMI)$(MPP),11)
$(error H264=1 requires HDMI=1 and MPP=1)
endif
endif
ifneq ($(filter-out 0 1,$(H264) $(USB) $(HDMI) $(HTTP) $(UVC) $(MPP)),)
$(error USB, HDMI, HTTP UVC H264 and MPP must be 0 or 1)
endif
ifneq ($(filter web web-start build/kvmweb,$(MAKECMDGOALS)),)
ifeq ($(HTTP)$(HDMI)$(UVC),100)
$(error Enable HDMI or UVC for the web console)
endif
endif
all: $(if $(filter 1,$(USB)),build/hidtest $(if $(filter opi5,$(BOARD)),build/hidctl),build/kvm_hid.o)

build:
	mkdir -p $@
build/%.o: src/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/libkvmhid.a: build/kvm_hid.o build/kvm_linux.o
	$(AR) rcs $@ $^
build/opi5-edid: board/opi5_edid.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LDFLAGS) -o $@
build/hidctl: board/opi5.c build/libkvmhid.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libkvmhid.a $(LDFLAGS) -o $@
build/hidtest: examples/hidtest.c build/libkvmhid.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libkvmhid.a $(LDFLAGS) -o $@
build/test: tests/test.c build/libkvmhid.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/libkvmhid.a $(LDFLAGS) -o $@
build/test-cli: tests/cli.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< $(LDFLAGS) -lutil -o $@
test: build/test build/hidtest build/test-cli test-config
	./build/test
	./build/test-cli
clean:
	rm -f build/*.o build/*.d build/libkvmhid.a build/hidtest build/hidctl build/test build/test-cli build/test-sanitize build/opi5-edid build/kvmweb build/libkvm.a build/test-video build/video-probe build/test-jpeg build/test-stats build/test-h264 build/pattern.h264 build/pair.h264 build/pair.mjpg build/index.html build/test-config build/test-stream
-include $(wildcard build/*.d)

# Include only the selected adapters. Rebuild affected objects and the archive on
# configuration changes, including when switching back to an older selection.
CIVET_ROOT ?= build/deps/usr
CIVET_LIB := lib/$(shell $(CC) -dumpmachine)
CONFIG_OBJS := build/config.o build/json.o build/store.o build/startup.o
.PHONY: test-config
test-config: build/test-config
	./build/test-config
build/test-config: tests/config.c $(CONFIG_OBJS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< $(CONFIG_OBJS) $(LDFLAGS) -o $@
build/%.o: config/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
EDID := $(if $(filter opi5-1-1,$(BOARD)-$(HDMI)-$(MPP)),1,0)
ifeq ($(EDID),1)
BOARD_OBJS := build/edid_runtime.o
build/edid_runtime.o: board/opi5_edid.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DKVM_BOARD_LIB -c $< -o $@
endif
# Board capabilities stay in the platform adapter. Application logic and
# network-independent streaming build without any CivetWeb headers.
PLATFORM_FLAGS := -DWITH_USB=$(USB) -DWITH_HDMI=$(HDMI) -DWITH_UVC=$(UVC) \
                  -DWITH_MPP=$(MPP) -DWITH_H264=$(H264) -DWITH_EDID=$(EDID)
build/platform.o: platform/linux.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PLATFORM_FLAGS) -c $< -o $@
build/stream.o: src/stream.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -DWITH_H264=$(H264) -c $< -o $@
CORE := $(CONFIG_OBJS) build/stream.o build/kvm_stats.o build/capture.o build/console.o build/kvm_hid.o
ifeq ($(USB),1)
CORE += build/kvm_linux.o
endif
ifneq ($(filter 1,$(HDMI) $(UVC)),)
CORE += build/v4l.o
endif
ifeq ($(H264),1)
CORE += build/avc_stream.o
.PHONY: test-h264 test-pair
test-pair: build/test-h264
	./build/test-h264 build/pair.h264 build/pair.mjpg
test-h264: build/test-h264
	./build/test-h264 build/pattern.h264
build/test-h264: tests/avc.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -pthread -o $@
endif
ifeq ($(HDMI),1)
CORE += build/backends.o build/hdmi.o build/pipeline.o build/jpeg_sw.o
build/hdmi.o build/backends.o build/pipeline.o: build/%.o: video/%.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DWITH_MPP=$(MPP) -DWITH_H264=$(H264) -c $< -o $@
ifeq ($(MPP),1)
CORE += build/jpeg_mpp.o
build/jpeg_mpp.o: video/jpeg_mpp.c FORCE | build
	$(CC) $(CPPFLAGS) -isystem $(MPP_INCLUDE) $(CFLAGS) -Wno-pedantic -DWITH_H264=$(H264) -c $< -o $@
VIDEO_LIBS += -lrga -lrockchip_mpp
endif
VIDEO_LIBS += -ljpeg
endif
ifeq ($(UVC),1)
CORE += build/uvc.o
endif
.PHONY: web modules web-start web-status web-stop web-password FORCE test-video
web-password:
	@sh web/password.sh "$(KVM_AUTH_FILE)"
modules: build/libkvm.a
build/libkvm.a: $(CORE) FORCE
	rm -f $@.tmp
	$(AR) rcs $@.tmp $(CORE)
	mv -f $@.tmp $@
build/%.o: video/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -c $< -o $@
build/console.o build/capture.o build/kvm_stats.o build/avc_stream.o: CFLAGS += -pthread
.PHONY: test-stats
test-stats: build/test-stats
	./build/test-stats
build/test-stats: tests/stats.c web/metrics.c build/kvm_stats.o FORCE
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -DWITH_H264=$(H264) tests/stats.c web/metrics.c build/kvm_stats.o $(LDFLAGS) -pthread -o $@
build/runtime.o: CFLAGS += -pthread
build/test-video: tests/video.c build/capture.o build/console.o build/kvm_hid.o build/kvm_stats.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/capture.o build/console.o build/kvm_hid.o build/kvm_stats.o $(LDFLAGS) -pthread -o $@
ifeq ($(HDMI),1)
.PHONY: test-jpeg
test-jpeg: build/test-jpeg
	./build/test-jpeg
build/test-jpeg: tests/jpeg.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -DWITH_MPP=$(MPP) $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -o $@
endif
.PHONY: video-probe
video-probe: build/video-probe
build/video-probe: examples/video.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DWITH_HDMI=$(HDMI) -DWITH_UVC=$(UVC) $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -pthread -o $@
# Keep memory tests runnable without V4L2, CivetWeb or MPP development files.
STREAM_TEST_OBJS := build/stream.o build/capture.o build/console.o build/kvm_hid.o build/kvm_stats.o
ifeq ($(H264),1)
STREAM_TEST_OBJS += build/avc_stream.o
endif
build/test-stream: tests/stream.c $(STREAM_TEST_OBJS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< $(STREAM_TEST_OBJS) $(LDFLAGS) -pthread -o $@
test-video: build/test-video build/test-stream
	./build/test-video
	./build/test-stream
ifeq ($(HTTP),1)
web: build/kvmweb
build/index.html: FORCE web/index.html web/avc.js web/stats.js web/settings.js web/settings.css web/settings.html | build
	@sed -e "/avc-module/r web/avc.js" -e "/stats-module/r web/stats.js" \
		-e "/settings-module/r web/settings.js" -e "/settings-markup/r web/settings.html" \
		-e "/settings-styles/r web/settings.css" web/index.html > $@.tmp
	mv -f $@.tmp $@
build/transport.o build/metrics.o: FORCE
build/%.o: web/%.c | build
	$(CC) $(CPPFLAGS) -I$(CIVET_ROOT)/include $(CFLAGS) -DWITH_H264=$(H264) -pthread -c $< -o $@
build/access.o: web/access.c web/access.h | build
	$(CC) $(CPPFLAGS) -I$(CIVET_ROOT)/include $(CFLAGS) -pthread -c $< -o $@
APP_OBJS := build/main.o build/runtime.o build/platform.o $(BOARD_OBJS)
HTTP_OBJS := build/api.o build/server.o build/transport.o build/metrics.o build/access.o
build/kvmweb: $(APP_OBJS) $(HTTP_OBJS) build/libkvm.a | build/index.html
	$(CC) $^ $(LDFLAGS) -L$(CIVET_ROOT)/$(CIVET_LIB) -Wl,-rpath,'$$ORIGIN/deps/usr/$(CIVET_LIB)' -lcivetweb $(VIDEO_LIBS) -pthread -o $@.tmp
	mv -f $@.tmp $@
web-start: web $(if $(filter opi5-1,$(BOARD)-$(USB)),build/hidctl)
	@test "$$(id -u)" != 0 || { echo "Run make as the normal login user"; exit 1; }
ifeq ($(KVM_AUTH),1)
	@test -s "$(KVM_AUTH_FILE)" || sh web/password.sh "$(KVM_AUTH_FILE)"
endif
ifeq ($(BOARD)-$(USB),opi5-1)
	sudo ./build/hidctl start
	sudo setfacl -m u:$$(id -un):w /dev/hidg0 /dev/hidg2
endif
	@systemctl is-active --quiet opi-kvm.service || sudo systemd-run --uid="$$(id -un)" --unit=opi-kvm --collect --working-directory="$(CURDIR)" \
		--property=NoNewPrivileges=yes --property=CapabilityBoundingSet=CAP_NET_BIND_SERVICE --property=AmbientCapabilities=CAP_NET_BIND_SERVICE \
		--property=Restart=on-failure --property=RestartSec=3 \
		$(foreach v,KVM_CONFIG KVM_REFRESH KVM_AUTH KVM_AUTH_FILE KVM_PORT KVM_SOURCE KVM_HDMI KVM_UVC KVM_KBD KVM_MOUSE KVM_FPS KVM_JPEG_QUALITY KVM_ENCODER KVM_H264_FPS KVM_H264_MBPS,$(if $($(v)),--setenv="$(v)=$($(v))")) "$(CURDIR)/build/kvmweb"
else
web: modules
web-start:
	@echo "HTTP=0: no web service"; exit 1
endif
web-status:
	systemctl status opi-kvm.service --no-pager
web-stop:
	@if systemctl show opi-kvm.service -p LoadState | grep -q '=loaded'; then sudo systemctl stop opi-kvm.service; fi
ifeq ($(BOARD)-$(USB),opi5-1)
	@for d in /dev/hidg0 /dev/hidg1 /dev/hidg2; do if test -c $$d && getfacl -cp $$d | grep -q "^user:$$(id -un):-w-"; then sudo setfacl -x u:$$(id -un) $$d; fi; done
endif

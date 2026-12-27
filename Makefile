CC ?= cc
AR ?= ar
CPPFLAGS += -Iinclude
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror -MMD -MP
.PHONY: all test clean
.DEFAULT_GOAL := all
include platform/ports.mk
KVM_REFRESH ?=
KVM_PORT ?= 80
KVM_AUTH ?= 0
KVM_AUTH_FILE ?= $(HOME)/.config/opi-kvm/htdigest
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
	rm -f build/*.o build/*.d build/libkvmhid.a build/hidtest build/hidctl build/test build/test-cli build/test-sanitize build/opi5-edid build/kvmweb build/libkvm.a build/test-video build/video-probe build/test-jpeg build/test-stats build/test-h264 build/pattern.h264 build/pair.h264 build/pair.mjpg build/index.html build/index.html.raw build/test-config build/test-stream build/test-hal build/embed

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
ifeq ($(EDID),1)
BOARD_OBJS := build/edid_runtime.o
build/edid_runtime.o: board/opi5_edid.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DKVM_BOARD_LIB -c $< -o $@
endif
# Board capabilities stay in the platform adapter. Application logic and
# network-independent streaming build without any CivetWeb headers.
build/platform.o: $(PLATFORM_SRC) FORCE | build
build/usb_port.o: $(USB_SRC) FORCE | build
build/uvc.o: $(UVC_SRC) FORCE | build
build/raw_input.o: $(RAW_SRC) FORCE | build
build/codecs.o: $(CODECS_SRC) FORCE | build
build/v4l_input.o: platform/common/v4l_input.c | build
build/v4l.o: platform/common/v4l.c | build
build/platform.o build/usb_port.o build/uvc.o build/raw_input.o build/codecs.o build/v4l_input.o build/v4l.o:
	$(CC) $(CPPFLAGS) $(PORT_INCLUDES) $(CFLAGS) $(PORT_FLAGS) -pthread -c $< -o $@
build/stream.o: src/stream.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -DWITH_H264=$(H264) -c $< -o $@
CORE := $(CONFIG_OBJS) build/stream.o build/kvm_stats.o build/capture.o build/console.o build/kvm_hid.o \
        build/platform.o build/default_port.o build/runtime.o $(BOARD_OBJS) $(PORT_OBJS)
# Portable services contain no HTTP server dependency.
CORE += build/socket.o build/api_dispatch.o build/metrics.o
build/socket.o build/api_dispatch.o build/metrics.o: build/%.o: services/%.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DWITH_H264=$(H264) -c $< -o $@
VIDEO_LIBS := $(PORT_LIBS)
ifeq ($(USB),1)
CORE += build/usb_port.o $(USB_OBJS)
endif
ifeq ($(H264),1)
CORE += build/avc_stream.o
endif
ifeq ($(HDMI),1)
CORE += build/backends.o build/hdmi.o build/pipeline.o build/frame.o build/raw_input.o build/codecs.o $(RAW_OBJS) $(CODEC_OBJS)
VIDEO_LIBS += $(CODEC_LIBS)
build/hdmi.o build/backends.o build/pipeline.o: build/%.o: video/%.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DWITH_H264=$(H264) -c $< -o $@
ifeq ($(SW_JPEG),1)
CORE += build/jpeg_sw.o
VIDEO_LIBS += -ljpeg
endif
endif
ifeq ($(UVC),1)
CORE += build/uvc.o $(UVC_OBJS)
endif
.PHONY: web modules web-start web-status web-stop web-password FORCE test-video
web-password:
	@sh web/password.sh "$(KVM_AUTH_FILE)"
modules: build/libkvm.a
build/libkvm.a: $(CORE) FORCE
	rm -f $@.tmp
	$(AR) rcs $@.tmp $(sort $(CORE))
	mv -f $@.tmp $@
build/%.o: video/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -c $< -o $@
build/console.o build/capture.o build/kvm_stats.o build/avc_stream.o: CFLAGS += -pthread
.PHONY: test-stats
test-stats: build/test-stats
	./build/test-stats
build/test-stats: tests/stats.c services/metrics.c build/kvm_stats.o FORCE
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -DWITH_H264=$(H264) tests/stats.c services/metrics.c build/kvm_stats.o $(LDFLAGS) -pthread -o $@
build/runtime.o: src/runtime.c FORCE | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -DWITH_H264=$(H264) -c $< -o $@
build/test-video: tests/video.c build/capture.o build/console.o build/kvm_hid.o build/kvm_stats.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/capture.o build/console.o build/kvm_hid.o build/kvm_stats.o $(LDFLAGS) -pthread -o $@
ifeq ($(HDMI),1)
.PHONY: test-jpeg
test-jpeg: build/test-jpeg
	./build/test-jpeg
build/test-jpeg: tests/jpeg.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -o $@
endif
.PHONY: embed
embed: build/embed
build/embed: examples/embed.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libkvm.a $(LDFLAGS) $(VIDEO_LIBS) -pthread -o $@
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
		-e "/settings-styles/r web/settings.css" web/index.html > $@.raw
	@sed 's/@VIDEO_BACKEND@/$(CODEC_LABEL)/g' $@.raw > $@.tmp
	@rm -f $@.raw
	mv -f $@.tmp $@
build/%.o: web/%.c | build
	$(CC) $(CPPFLAGS) -I$(CIVET_ROOT)/include $(CFLAGS) -DWITH_H264=$(H264) -pthread -c $< -o $@
build/access.o: web/access.c web/access.h | build
	$(CC) $(CPPFLAGS) -I$(CIVET_ROOT)/include $(CFLAGS) -pthread -c $< -o $@
APP_OBJS := build/main.o
HTTP_OBJS ?= build/api.o build/server.o build/transport.o build/access.o
HTTP_LIBS ?= -L$(CIVET_ROOT)/$(CIVET_LIB) -Wl,-rpath,'$$ORIGIN/deps/usr/$(CIVET_LIB)' -lcivetweb
build/kvmweb: $(APP_OBJS) $(HTTP_OBJS) build/libkvm.a | build/index.html
	$(CC) $^ $(LDFLAGS) $(HTTP_LIBS) $(VIDEO_LIBS) -pthread -o $@.tmp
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

# Dependency files from a different port must not override the selected source.
# Replaceable adapters already rebuild on every invocation.
PORT_DEPS := build/platform.d build/usb_port.d build/uvc.d build/raw_input.d build/codecs.d
-include $(filter-out $(PORT_DEPS),$(wildcard build/*.d))

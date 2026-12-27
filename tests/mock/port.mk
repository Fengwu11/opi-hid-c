# Deliberately no Linux video, HID, HTTP, JPEG or platform SDK dependency.
MOCK_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
HAS_AVC := 1
HDMI := 1
UVC := 0
USB := 1
HTTP := 0
SW_JPEG := 0
RAW_SRC := $(MOCK_DIR)input.c
RAW_OBJS :=
CODECS_SRC := $(MOCK_DIR)codecs.c
USB_SRC := $(MOCK_DIR)usb.c
USB_OBJS :=

.PHONY: test-hal
test-hal: build/test-hal
	./build/test-hal
build/test-hal: $(MOCK_DIR)test.c build/libkvm.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $< build/libkvm.a -pthread $(LDFLAGS) -o $@

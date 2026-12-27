# PORT_MK may be outside this tree. The defaults use POSIX, V4L2 and
# Linux gadget nodes. Set these variables in a port to replace adapters.
ifneq ($(filter orangepi5plus,$(BOARD)),)
override BOARD := opi5
endif
ifndef BOARD
BOARD := $(if $(or $(PORT),$(PORT_MK),$(PLATFORM)),generic,opi5)
endif
PORT ?= $(if $(PLATFORM),$(PLATFORM),$(if $(filter opi5,$(BOARD)),rockchip,generic))
PORT_MK ?= platform/$(PORT)/port.mk
include $(PORT_MK)
HDMI ?= 1
UVC ?= 1
USB ?= 1
HTTP ?= 1
HAS_AVC ?= 0
HAS_DMA ?= 0
HAS_EDID ?= 0
CODEC_LABEL ?= HW
H264 ?= $(if $(filter 11,$(HDMI)$(HAS_AVC)),1,0)
ifeq ($(H264),1)
ifneq ($(HAS_AVC),1)
$(error Selected port does not provide an AVC encoder)
endif
endif
EDID := $(if $(filter opi5-1-1,$(BOARD)-$(HDMI)-$(HAS_EDID)),1,0)
SW_JPEG ?= 1
ifneq ($(filter-out 0 1,$(H264) $(USB) $(HDMI) $(HTTP) $(UVC) $(HAS_AVC) $(HAS_DMA) $(HAS_EDID) $(SW_JPEG)),)
$(error Feature flags must be 0 or 1)
endif

PLATFORM_SRC ?= platform/linux.c
USB_SRC ?= platform/common/usb.c
UVC_SRC ?= platform/common/uvc.c
RAW_SRC ?= platform/generic/input.c
CODECS_SRC ?= platform/generic/codecs.c
RAW_OBJS ?= build/v4l_input.o build/v4l.o
UVC_OBJS ?= build/v4l.o
USB_OBJS ?= build/kvm_linux.o
PORT_FLAGS = -DWITH_USB=$(USB) -DWITH_HDMI=$(HDMI) -DWITH_UVC=$(UVC) \
             -DWITH_H264=$(H264) -DWITH_EDID=$(EDID) -DWITH_DMA=$(HAS_DMA)
PORT_INCLUDES = -Ivideo -Iplatform/common $(PORT_CPPFLAGS)

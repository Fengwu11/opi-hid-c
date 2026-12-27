# V4L2 receiver via explicit KVM_HDMI path, software JPEG and UVC passthrough.
ifneq ($(filter 1,$(MPP)),)
$(error Use PORT=rockchip BOARD=generic for the Rockchip SDK)
endif

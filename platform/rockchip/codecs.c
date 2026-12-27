#include "encoder.h"
extern const struct video_converter rk_converter;
const struct encoder_backend video_backend={
    .software=&jpeg_software,.jpeg=&jpeg_rockchip,.converter=&rk_converter,
    .name="MPP",.force_mode="mpp",
#if WITH_H264
    .avc=&avc_rockchip,.pair=mpp_encode_pair,
#endif
};

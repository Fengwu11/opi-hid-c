#include "kvm_encoder.h"
extern const struct video_encoder jpeg_software;
const struct encoder_backend video_backend={.software=&jpeg_software};

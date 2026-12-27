/* Compatibility for existing JPEG callers. */
#include "encoder.h"
#define jpeg_params encoder_params
#define jpeg_codec video_encoder

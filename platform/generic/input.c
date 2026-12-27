#include "v4l_input.h"
#include <unistd.h>

/* A generic board must supply the receiver path. Never guess a camera. */
static int present(const char *path) { return path && access(path,F_OK)==0; }
static void *start(const char *path,struct frame_format *layout)
{
    return path?v4l_input_open(path,layout,NULL,0):NULL;
}
const struct raw_input kvm_raw_input={present,start,v4l_input_read,v4l_input_close};

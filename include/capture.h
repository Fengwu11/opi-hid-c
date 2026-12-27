#ifndef KVM_CAPTURE_H
#define KVM_CAPTURE_H
#include <stddef.h>
#include <stdint.h>

#define MAX_JPEG (8u*1024*1024)
/* A valid input frame with no JPEG payload (idle, paced, or AVC only). */
#define CAPTURE_ALIVE 2
struct video_source {
    const char *name;
    /* Each instance owns one worker. open() returns NULL when unavailable.
     * read() returns -1 on failure, 0 on timeout/skip, 1 with borrowed JPEG
     * valid until next read or close, or CAPTURE_ALIVE without a payload. Bound blocking time for shutdown. */
    void *(*open)(const char *path);
    int (*read)(void *ctx,const void **jpeg,size_t *size);
    void (*close)(void *ctx);
};
struct video_input { const struct video_source *ops; const char *path; };
struct video_cursor { uint64_t sequence, generation; const char *name; };
int hdmi_present(void);
int uvc_present(const char *path);
extern const struct video_source video_hdmi, video_uvc;
/* Highest priority first. Configuration and names must outlive capture_stop. */
int capture_start(const struct video_input *inputs,size_t count);
void capture_stop(void);
int64_t clock_ms(void);
/* Caller frees the returned copy. Initialize cursor to zero per viewer. */
size_t capture_copy(void **jpeg,struct video_cursor *cursor);
/* Same ownership as capture_copy. Wait at most timeout_ms for a new frame. */
size_t capture_wait(void **jpeg,struct video_cursor *cursor,unsigned timeout_ms);
const char *capture_source_name(void);
const struct video_source *capture_active(void);
uint64_t capture_generation(void);
uint64_t capture_generation_for(const struct video_source *ops);
/* Library users default to continuous JPEG. Servers opt into demand mode. */
void capture_on_demand(int enabled);
void capture_jpeg_subscribe(int delta);
int capture_jpeg_wanted(void);
#endif

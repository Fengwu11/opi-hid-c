#define _POSIX_C_SOURCE 200809L
#include "kvm_config.h"
#include "kvm_startup.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    struct kvm_caps all={1,1,1,1,1,1},generic={0,1,0,0,0,0};
    struct kvm_config c=config_defaults(all),old=c;
    assert(config_valid(&c,all));
    c.h264_fps=120;
    assert(config_valid(&c,all));
    c.h264_fps=121;
    assert(!config_valid(&c,all));
    c.h264_fps=60;
    assert(!config_patch(&c,"{\"video\":{\"codec\":\"h264\",\"fps\":50},\"usb\":{\"mouse\":false}}"));
    assert(c.quality==82 && c.codec==CODEC_H264 && c.fps==50 && c.keyboard && !c.mouse);
    assert(config_valid(&c,all) && !config_valid(&c,generic));
    const char *bad[]={"", "{}", "{\"video\":{}}","{\"video\":{\"fps\":8,\"fps\":7}}",
      "{\"usb\":{\"keyboard\":1}}","{\"usb\":{\"mouse\":true},\"usb\":{\"mouse\":false}}",
      "{\"video\":{\"fps\":4294967297}}","{\"video\":{\"fps\":01}}","{\"video\":{\"fps\":60}}trailing",
      "{\"video\":{\"codec\":\"bad\"}}","{\"video\":{\"mouse\":false}}",
      "{\"video\":{\"fps\":30},\"http\":{\"port\":8080}}"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) assert(config_patch(&c,bad[i]) && c.fps==50);
    char file[]="build/test-conf-XXXXXX";
    int fd=mkstemp(file);
    assert(fd>=0);
    close(fd);
    assert(!config_save(file,&c) && !config_load(file,&old));
    assert(old.fps==50 && old.codec==CODEC_H264 && !old.mouse);
    /* Environment overrides are process-local. Never touch user settings. */
    const char *keys[]={"KVM_SOURCE","KVM_FPS","KVM_REFRESH","KVM_JPEG_QUALITY",
                        "KVM_H264_MBPS","KVM_H264_FPS"};
    for (size_t i=0;i<sizeof keys/sizeof *keys;i++) assert(!unsetenv(keys[i]));
    assert(!startup_config(&old,all,file,0));
    assert(old.fps==50 && old.codec==CODEC_H264 && !old.mouse);
    assert(!setenv("KVM_H264_FPS","120",1));
    assert(!setenv("KVM_SOURCE","hdmi",1));
    assert(!startup_config(&old,all,file,0));
    assert(old.source==SOURCE_HDMI && old.fps==50 && old.h264_fps==120);
    assert(!startup_config(&old,generic,file,1));
    assert(old.source==SOURCE_UVC && old.codec==CODEC_MJPEG);
    assert(!old.keyboard && !old.mouse && !old.refresh);
    assert(!unlink(file));
    assert(!config_patch(&c,"{\"video\":{\"source\":\"uvc\"}}") && !config_valid(&c,all));
    c=config_defaults(generic);
    assert(config_valid(&c,generic));
    assert(!config_patch(&c,"{\"video\":{\"fps\":121}}") && !config_valid(&c,generic));
    puts("OK: config defaults, JSON, invalid updates, platform gates, atomic roundtrip");
}

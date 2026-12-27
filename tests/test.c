#include "kvm_hid.h"
#include "kvm_linux.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct capture { uint8_t keyboard[8], mouse[6]; int calls, error; };
static int record(void *ctx, enum kvm_device dev, const uint8_t *data, size_t len)
{
    struct capture *c=ctx;
    c->calls++;
    assert(dev==KVM_KEYBOARD ? len==8 : (len==4 || len==6));
    memcpy(dev==KVM_KEYBOARD ? c->keyboard : c->mouse,data,len);
    return dev==KVM_KEYBOARD ? c->error : 0;
}
int main(void)
{
    struct capture c={0};
    kvm_hid h={record,&c};
    uint8_t keys[]={4,5,6,7,8,0x73}, mods, key;
    assert(kvm_keyboard_desc_len==63 && kvm_mouse_desc_len==52);
    assert(!kvm_keyboard(&h,KVM_LSHIFT,keys,6));
    assert(!memcmp(c.keyboard,(uint8_t[]){2,0,4,5,6,7,8,0x73},8));
    assert(!kvm_mouse(&h,KVM_LEFT|KVM_MIDDLE,-127,127,-1));
    assert(!memcmp(c.mouse,(uint8_t[]){5,129,127,255},4));
    assert(kvm_keyboard(&h,0,keys,7)==-EINVAL);
    assert(kvm_keyboard(&h,0,NULL,1)==-EINVAL);
    assert(kvm_keyboard(&h,0,(uint8_t[]){4,4},2)==-EINVAL);
    assert(kvm_keyboard(&h,0,(uint8_t[]){0x74},1)==-EINVAL);
    assert(kvm_mouse(&h,8,0,0,0)==-EINVAL);
    assert(kvm_mouse(&h,0,-128,0,0)==-ERANGE);
    assert(kvm_mouse(&h,0,0,128,0)==-ERANGE);
    assert(kvm_mouse(&h,0,0,0,-128)==-ERANGE);
    assert(c.calls==2);
    c.error=-EIO;
    assert(kvm_release_all(&h)==-EIO && c.calls==4);
    assert(!memcmp(c.keyboard,(uint8_t[8]){0},8) && !memcmp(c.mouse,(uint8_t[4]){0},4));
    assert(!kvm_absolute(&h,5,0x1234,32767,-1));
    assert(!memcmp(c.mouse,(uint8_t[]){5,0x34,0x12,0xff,0x7f,255},6));
    assert(!kvm_absolute(&h,0,0,16384,0));
    assert(!memcmp(c.mouse,(uint8_t[]){0,0,0,0,64,0},6));
    assert(kvm_absolute(&h,0,-1,0,0)==-ERANGE);
    assert(kvm_absolute(&h,0,0,32768,0)==-ERANGE);
    assert(kvm_absolute(&h,8,0,0,0)==-EINVAL);
    assert(kvm_absolute(&h,0,0,0,-128)==-ERANGE);
    assert(c.calls==6);
    for (int i=32;i<127;i++) {
        assert(!kvm_us_key((char)i,&mods,&key));
        assert(key>=4 && key<=56 && (mods==0 || mods==KVM_LSHIFT));
    }
    assert(!kvm_us_key('A',&mods,&key) && mods==2 && key==4);
    assert(!kvm_us_key('5',&mods,&key) && !mods && key==34);
    assert(!kvm_us_key('?',&mods,&key) && mods==2 && key==56);
    assert(kvm_us_key('\n',&mods,&key)==-EINVAL);
    kvm_linux io;
    assert(kvm_linux_open(&io,"/dev/null","/dev/nonexistent-kvm-test",100)==-ENOENT);
    assert(io.fd[0]==-1 && io.fd[1]==-1);
    puts("OK: HID reports, release, errors, 95 printable US characters, Linux cleanup");
    return 0;
}

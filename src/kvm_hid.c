#include "kvm_hid.h"
#include <errno.h>
#include <string.h>

/* Modifiers, reserved, 6-key array. LED output is one byte. */
const uint8_t kvm_keyboard_desc[] = {
    0x05,1, 0x09,6, 0xa1,1, 0x05,7, 0x19,0xe0, 0x29,0xe7,
    0x15,0, 0x25,1, 0x75,1, 0x95,8, 0x81,2, 0x95,1, 0x75,8, 0x81,1,
    0x95,5, 0x75,1, 0x05,8, 0x19,1, 0x29,5, 0x91,2, 0x95,1, 0x75,3, 0x91,1,
    0x95,6, 0x75,8, 0x15,0, 0x25,0x73, 0x05,7, 0x19,0, 0x29,0x73, 0x81,0, 0xc0
};
/* Three buttons, five padding bits, X, Y and vertical wheel. */
const uint8_t kvm_mouse_desc[] = {
    0x05,1, 0x09,2, 0xa1,1, 0x09,1, 0xa1,0, 0x05,9, 0x19,1, 0x29,3,
    0x15,0, 0x25,1, 0x95,3, 0x75,1, 0x81,2, 0x95,1, 0x75,5, 0x81,1,
    0x05,1, 0x09,0x30, 0x09,0x31, 0x09,0x38, 0x15,0x81, 0x25,0x7f,
    0x75,8, 0x95,3, 0x81,6, 0xc0,0xc0
};
const size_t kvm_keyboard_desc_len = sizeof kvm_keyboard_desc;
const size_t kvm_mouse_desc_len = sizeof kvm_mouse_desc;

/* Mouse application, pointer, three buttons, 16-bit absolute X/Y and
 * signed 8-bit relative vertical wheel. No boot protocol or report ID. */
const uint8_t kvm_absolute_desc[] = {
    0x05,1, 0x09,2, 0xa1,1, 0x09,1, 0xa1,0,
    0x05,9, 0x19,1, 0x29,3, 0x15,0, 0x25,1,
    0x75,1, 0x95,3, 0x81,2, 0x75,5, 0x95,1, 0x81,1,
    0x05,1, 0x09,0x30, 0x09,0x31, 0x15,0, 0x26,0xff,0x7f,
    0x75,16, 0x95,2, 0x81,2,
    0x09,0x38, 0x15,0x81, 0x25,0x7f, 0x75,8, 0x95,1, 0x81,6,
    0xc0,0xc0
};
const size_t kvm_absolute_desc_len=sizeof kvm_absolute_desc;

int kvm_absolute(kvm_hid *h, uint8_t buttons, int x, int y, int wheel)
{
    if (!h || !h->write || buttons>7) return -EINVAL;
    if (x<0 || x>KVM_ABS_MAX || y<0 || y>KVM_ABS_MAX ||
        wheel < -127 || wheel > 127) return -ERANGE;
    uint8_t r[KVM_ABS_BYTES]={buttons,(uint8_t)x,(uint8_t)(x>>8),
                              (uint8_t)y,(uint8_t)(y>>8),(uint8_t)wheel};
    return h->write(h->ctx,KVM_MOUSE,r,sizeof r);
}

int kvm_keyboard(kvm_hid *h, uint8_t mods, const uint8_t *keys, size_t n)
{
    uint8_t r[KVM_KEY_BYTES] = {mods, 0};
    if (!h || !h->write || n > KVM_MAX_KEYS || (n && !keys)) return -EINVAL;
    for (size_t i=0; i<n; i++) {
        if (keys[i] < 4 || keys[i] > 0x73 || memchr(keys, keys[i], i))
            return -EINVAL;
        r[i+2] = keys[i];
    }
    return h->write(h->ctx, KVM_KEYBOARD, r, sizeof r);
}

int kvm_mouse(kvm_hid *h, uint8_t buttons, int dx, int dy, int wheel)
{
    if (!h || !h->write || buttons > 7) return -EINVAL;
    if (dx < -127 || dx > 127 || dy < -127 || dy > 127 ||
        wheel < -127 || wheel > 127) return -ERANGE;
    uint8_t r[KVM_MOUSE_BYTES] = {buttons, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel};
    return h->write(h->ctx, KVM_MOUSE, r, sizeof r);
}

int kvm_release_all(kvm_hid *h)
{
    int a = kvm_keyboard(h, 0, NULL, 0);
    int b = kvm_mouse(h, 0, 0, 0, 0);
    return a ? a : b;
}

int kvm_us_key(char ch, uint8_t *mods, uint8_t *usage)
{
    static const char plain[] = "1234567890 -=[]\\;'`,./";
    static const char shift[] = "!@#$%^&*() _+{}|:\"~<>?";
    static const uint8_t codes[] = {30,31,32,33,34,35,36,37,38,39,44,45,46,47,48,49,
                                    51,52,53,54,55,56};
    if (!mods || !usage || ch < 32 || ch > 126) return -EINVAL;
    *mods = 0;
    if (ch >= 'a' && ch <= 'z') *usage = (uint8_t)(ch-'a'+4);
    else if (ch >= 'A' && ch <= 'Z') {
        *usage = (uint8_t)(ch-'A'+4);
        *mods = KVM_LSHIFT;
    } else {
        const char *p = strchr(plain, ch);
        if (p) *usage = codes[p-plain];
        else {
            p = strchr(shift, ch);
            if (!p) return -EINVAL;
            *mods = KVM_LSHIFT;
            *usage = codes[p-shift];
        }
    }
    return 0;
}

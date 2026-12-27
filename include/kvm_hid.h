#ifndef KVM_HID_H
#define KVM_HID_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum kvm_device { KVM_KEYBOARD, KVM_MOUSE };
enum { KVM_LEFT=1, KVM_RIGHT=2, KVM_MIDDLE=4 };
enum { KVM_LCTRL=1, KVM_LSHIFT=2, KVM_LALT=4, KVM_LGUI=8,
       KVM_RCTRL=16, KVM_RSHIFT=32, KVM_RALT=64, KVM_RGUI=128 };
enum { KVM_KEY_BYTES=8, KVM_MOUSE_BYTES=4, KVM_MAX_KEYS=6 };
enum { KVM_ABS_BYTES=6, KVM_ABS_MAX=32767 };
/* Synchronous transport, return 0 or negative errno. Copy data before returning
 * if queueing asynchronously. Serialize calls per physical device. */
typedef int (*kvm_write_fn)(void *ctx, enum kvm_device dev, const uint8_t *data, size_t len);
typedef struct { kvm_write_fn write; void *ctx; } kvm_hid;
extern const uint8_t kvm_keyboard_desc[], kvm_mouse_desc[];
extern const size_t kvm_keyboard_desc_len, kvm_mouse_desc_len;
extern const uint8_t kvm_absolute_desc[];
extern const size_t kvm_absolute_desc_len;

/* Complete state, not a delta. Empty keyboard state releases all keys.
 * Key usages 0x04..0x73. Modifiers are supplied separately. */
int kvm_keyboard(kvm_hid *h, uint8_t modifiers, const uint8_t *keys, size_t count);
/* Relative axes and wheel are -127..127. Buttons are the current held mask. */
int kvm_mouse(kvm_hid *h, uint8_t buttons, int dx, int dy, int wheel);
/* Use the absolute endpoint instead of the relative one. Release at last x/y. */
int kvm_absolute(kvm_hid *h, uint8_t buttons, int x, int y, int wheel);
/* For the original relative mouse and keyboard pair. */
int kvm_release_all(kvm_hid *h);
/* Printable US ASCII only. No line breaks or layout/lock-state handling. */
int kvm_us_key(char ch, uint8_t *modifiers, uint8_t *usage);
#ifdef __cplusplus
}
#endif
#endif

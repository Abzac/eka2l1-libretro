/* NGVM and EKA2L1 use the same validated profile reader and shoulder state machine. */
#include <stdbool.h>
#include <limits.h>
#include <errno.h>
static struct { uint32_t bindings[14]; } m;
#include "card_keys.h"
static uint32_t guest_keys;
static uint16_t last_raw;
static void poll(void) {
    pthread_mutex_lock(&phone->lock);
    if (phone->ir != phone->iw)
        last_raw = phone->buttons[phone->ir++ % INPUT_CAPACITY];
    pthread_mutex_unlock(&phone->lock);
    guest_keys = machine_pad_keys(last_raw);
}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
    (void)index;
    if (port) return 0;
    if (device == RETRO_DEVICE_KEYBOARD && id >= RETROK_0 && id <= RETROK_9) {
        uint32_t mask = 1u << (12 + id - RETROK_0);
        if (id == RETROK_9) mask |= 1u << 7;
        return !!(guest_keys & mask);
    }
    if (device != RETRO_DEVICE_JOYPAD || id >= 16) return 0;
    static const uint32_t keys[16] = {
        [RETRO_DEVICE_ID_JOYPAD_B] = 1u<<4,
        [RETRO_DEVICE_ID_JOYPAD_Y] = 1u<<5,
        [RETRO_DEVICE_ID_JOYPAD_SELECT] = 1u<<26,
        [RETRO_DEVICE_ID_JOYPAD_UP] = 1u<<0, [RETRO_DEVICE_ID_JOYPAD_DOWN] = 1u<<1,
        [RETRO_DEVICE_ID_JOYPAD_LEFT] = 1u<<2, [RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1u<<3,
        [RETRO_DEVICE_ID_JOYPAD_A] = (1u<<6) | (1u<<11),
        [RETRO_DEVICE_ID_JOYPAD_L] = (1u<<8) | (1u<<24),
        [RETRO_DEVICE_ID_JOYPAD_R] = (1u<<9) | (1u<<25),
        [RETRO_DEVICE_ID_JOYPAD_L2] = 1u<<22,
        [RETRO_DEVICE_ID_JOYPAD_R2] = (1u<<23) | (1u<<10)
    };
    /* NGVM's legacy alias "y" means digit 9. */
    return !!(guest_keys & keys[id]);
}
static bool load_profile(const char *card) {
    const char *map = getenv("EKA_DEFAULT_KEYS");
    if (!map) return false;
    for (unsigned i = 0; i < 14; i++) {
        char *end;
        long v = strtol(map, &end, 10);
        if (end == map || v < 0 || v >= 27 || (i == 13 ? *end != 0 : *end != ',')) return false;
        m.bindings[i] = 1u << v;
        map = end + (i != 13);
    }
    return read_card_keys(card);
}

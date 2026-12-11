#ifndef NGAGE_HANDHELD_LINK_H
#define NGAGE_HANDHELD_LINK_H
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <time.h>

enum { W = 176, H = 208, RATE = 44100, AUDIO_CAPACITY = 8192, INPUT_CAPACITY = 64 };
struct phone_lcd {
    pthread_mutex_t lock;
    _Atomic unsigned stop, stopped, ready;
    _Atomic uint64_t heartbeat;
    unsigned serial, ar, aw, ir, iw;
    uint16_t last_buttons, buttons[INPUT_CAPACITY];
    int16_t pcm[AUDIO_CAPACITY][2];
    uint16_t image[W * H];
};
static inline uint64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}
#endif

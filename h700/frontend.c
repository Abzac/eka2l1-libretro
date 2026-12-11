#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "libretro.h"
#include "link.h"

extern char **environ;
static retro_environment_t environment;
static retro_video_refresh_t video;
static retro_input_poll_t poll;
static retro_input_state_t input;
static retro_audio_sample_batch_t batch;
static retro_audio_sample_t sound;
static struct phone_lcd *phone;
static pid_t worker;
static unsigned serial, pending, begin;
static uint16_t screen[W*H];
static int16_t pcm[2048][2];
static bool trace;
static bool verify_audio;
static bool closing;

void retro_set_environment(retro_environment_t cb) { environment = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { batch = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { sound = cb; }
void retro_set_input_state(retro_input_state_t cb) { input = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll = cb; }
void retro_init(void) {}

static void release_worker(void) {
    if (worker > 0) {
        atomic_store(&phone->stop, 1);
        for (unsigned i = 0; i < 120; i++) {
            kill(worker, SIGCONT);
            int status;
            if (waitpid(worker, &status, WNOHANG) == worker) {
                if (status) fprintf(stderr, "EKA2L1 worker ended with wait status %d\n", status);
                worker = 0;
                break;
            }
            usleep(25000);
        }
        if (worker > 0) {
            fprintf(stderr, "EKA2L1 worker exceeded its three-second shutdown deadline\n");
            kill(worker, SIGKILL);
            while (waitpid(worker, NULL, 0) < 0 && errno == EINTR) {}
            worker = 0;
        }
    }
    if (phone) { munmap(phone, sizeof *phone); phone = NULL; }
    pending = begin = serial = 0;
    closing = false;
}

bool retro_load_game(const struct retro_game_info *game) {
    const char *ipc = getenv("EKA_IPC"), *runner = getenv("EKA_WORKER");
    const char *system = getenv("EKA_SYSTEM"), *content = getenv("EKA_CONTENT");
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (!game || !game->path || !ipc || !runner || !system || !content ||
        !environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt)) return false;
    trace = getenv("EKA_INPUT_TRACE") != NULL;
    verify_audio = getenv("EKA_VERIFY_PCM") != NULL;
    int fd = open(ipc, O_CREAT | O_TRUNC | O_RDWR, 0600);
    if (fd < 0) return false;
    if (ftruncate(fd, sizeof *phone) == 0) {
        void *mem = mmap(NULL, sizeof *phone, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (mem != MAP_FAILED) phone = mem;
    }
    close(fd);
    if (!phone) return false;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST);
    int rc = pthread_mutex_init(&phone->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    if (rc) { release_worker(); return false; }
    atomic_store(&phone->heartbeat, monotonic_ns());
    char *args[] = {"/bin/sh", (char *)runner, (char *)system, (char *)content, (char *)game->path, NULL};
    rc = posix_spawn(&worker, args[0], NULL, NULL, args, environ);
    if (rc) { worker = 0; release_worker(); return false; }
    return true;
}

void retro_run(void) {
    if (!phone || worker <= 0) return;
    int status;
    if (waitpid(worker, &status, WNOHANG) == worker) {
        worker = 0;
        fprintf(stderr, "EKA2L1 guest exited (%d)\n", status);
        environment(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
        return;
    }
    if (atomic_load(&phone->stop)) {
        /* Symbian has already reported the application's exit. Its graphics
         * driver may still be joining threads. RetroArch can start unloading
         * immediately; release_worker owns the bounded teardown. */
        if (!closing) {
            closing = true;
            fprintf(stderr, "EKA2L1 application closed, returning to the game list\n");
            environment(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
        }
        return;
    }
    atomic_store(&phone->heartbeat, monotonic_ns());
    if (atomic_load(&phone->stopped)) kill(worker, SIGCONT);
    poll();
    unsigned mask = 0;
    for (unsigned i=0; i<14; i++)
        if (input(0, RETRO_DEVICE_JOYPAD, 0, i)) mask |= 1u << i;
    bool fresh = false;
    int rc = pthread_mutex_lock(&phone->lock);
    if (rc == EOWNERDEAD) { pthread_mutex_consistent(&phone->lock); rc = 0; }
    if (!rc) {
        if (mask != phone->last_buttons) {
            if (phone->iw - phone->ir == INPUT_CAPACITY) phone->ir++;
            phone->buttons[phone->iw++ % INPUT_CAPACITY] = mask;
            phone->last_buttons = mask;
            if (trace) fprintf(stderr, "EKA2L1 SP input %04x\n", mask);
        }
        if (serial != phone->serial) {
            memcpy(screen, phone->image, sizeof screen);
            serial = phone->serial;
            fresh = true;
        }
        if (!pending) {
            unsigned available = phone->aw - phone->ar;
            pending = available > 2048 ? 2048 : available;
            begin = 0;
            unsigned off = phone->ar % AUDIO_CAPACITY;
            unsigned first = AUDIO_CAPACITY - off;
            if (first > pending) first = pending;
            memcpy(pcm, phone->pcm + off, first * sizeof *pcm);
            memcpy(pcm + first, phone->pcm, (pending - first) * sizeof *pcm);
            phone->ar += pending;
        }
        pthread_mutex_unlock(&phone->lock);
    }
    video(fresh || !serial ? screen : NULL, W, H, W * 2);
    if (pending) {
        size_t used = pending;
        if (batch) used = batch(pcm[begin], pending);
        else if (sound)
            for (unsigned i = begin; i < begin + pending; i++) sound(pcm[i][0], pcm[i][1]);
        if (used > pending) used = pending;
        if (verify_audio && used) {
            int peak=0;
            for (unsigned i=begin; i<begin+used; i++)
                for (unsigned c=0; c<2; c++) if (abs(pcm[i][c])>peak) peak=abs(pcm[i][c]);
            if (peak) { fprintf(stderr,"EKA2L1 RetroArch accepted %zu stereo frames, peak %d at 44100 Hz\n",used,peak); verify_audio=false; }
        }
        begin += (unsigned)used;
        pending -= (unsigned)used;
    }
}

void retro_unload_game(void) { release_worker(); }
void retro_deinit(void) { release_worker(); }
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_get_system_info(struct retro_system_info *i) {
    *i = (struct retro_system_info){.library_name="EKA2L1",.library_version="0.0.9 H700",
        .valid_extensions="mmc",.need_fullpath=true,.block_extract=true};
}
void retro_get_system_av_info(struct retro_system_av_info *i) {
    *i = (struct retro_system_av_info){.geometry={W,H,W,H,(float)W/H},.timing={60,RATE}};
}
void retro_set_controller_port_device(unsigned p,unsigned d) {(void)p;(void)d;}
void retro_reset(void) {}
size_t retro_serialize_size(void) { return 0; }
bool retro_serialize(void *p,size_t n) {(void)p;(void)n;return false;}
bool retro_unserialize(const void *p,size_t n) {(void)p;(void)n;return false;}
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i,bool b,const char *s) {(void)i;(void)b;(void)s;}
bool retro_load_game_special(unsigned t,const struct retro_game_info *g,size_t n) {(void)t;(void)g;(void)n;return false;}
unsigned retro_get_region(void) {return RETRO_REGION_NTSC;}
void *retro_get_memory_data(unsigned n) {(void)n;return NULL;}
size_t retro_get_memory_size(unsigned n) {(void)n;return 0;}

#define _GNU_SOURCE
#define GL_GLEXT_PROTOTYPES 1
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "libretro.h"
#include "link.h"
#include <signal.h>
#include <sys/prctl.h>


static struct phone_lcd *phone;
static struct retro_hw_render_callback *hw;
static GLuint target;
static const char *system_dir;
#include "input.h"
static uintptr_t framebuffer(void){return target;}
static retro_proc_address_t entry(const char *n){return (retro_proc_address_t)eglGetProcAddress(n);}
static void logger(enum retro_log_level level,const char *fmt,...){
    (void)level;va_list ap;va_start(ap,fmt);vfprintf(stderr,fmt,ap);va_end(ap);
}
static bool environment(unsigned cmd,void *arg){
    if(cmd==RETRO_ENVIRONMENT_GET_LOG_INTERFACE){((struct retro_log_callback*)arg)->log=logger;return true;}
    if(cmd==RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY){*(const char**)arg=system_dir;return true;}
    if(cmd==RETRO_ENVIRONMENT_SET_HW_RENDER){
        hw=arg;hw->get_proc_address=entry;hw->get_current_framebuffer=framebuffer;
        return hw->context_type==RETRO_HW_CONTEXT_OPENGL_CORE;
    }
    if(cmd==RETRO_ENVIRONMENT_SHUTDOWN){
        fprintf(stderr,"EKA2L1 requested content shutdown\n");
        atomic_store(&phone->stop,1);
        return true;
    }
    return cmd==RETRO_ENVIRONMENT_SET_PIXEL_FORMAT || cmd==RETRO_ENVIRONMENT_SET_GEOMETRY;
}
static void video(const void *frame,unsigned w,unsigned h,size_t pitch){
    (void)pitch;
    if(frame!=RETRO_HW_FRAME_BUFFER_VALID || w!=W || h!=H)return;
    static unsigned char rgba[H][W][4];
    static uint16_t converted[H][W];
    GLint old;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,target);glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)old);
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
        const unsigned char *p=rgba[H-1-y][x];
        converted[y][x]=(uint16_t)(((p[0]>>3)<<11)|((p[1]>>2)<<5)|(p[2]>>3));
    }
    pthread_mutex_lock(&phone->lock);
    memcpy(phone->image,converted,sizeof converted);phone->serial++;
    pthread_mutex_unlock(&phone->lock);
}
static bool open_gl(void){
    PFNEGLGETPLATFORMDISPLAYEXTPROC get=(PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d=get?get(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,NULL):EGL_NO_DISPLAY;
    EGLint major,minor,n;EGLConfig cfg;
    EGLint settings[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
    if(d==EGL_NO_DISPLAY || !eglInitialize(d,&major,&minor) || !eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(d,settings,&cfg,1,&n) || !n)return false;
    EGLint ctx_opts[]={EGL_CONTEXT_MAJOR_VERSION_KHR,3,EGL_CONTEXT_MINOR_VERSION_KHR,3,EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT_KHR,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ctx_opts);
    EGLint pb_opts[]={EGL_WIDTH,32,EGL_HEIGHT,32,EGL_NONE};
    EGLSurface pb=eglCreatePbufferSurface(d,cfg,pb_opts);
    if(!eglMakeCurrent(d,pb,pb,ctx))return false;
    const char *renderer=(const char*)glGetString(GL_RENDERER);
    fprintf(stderr,"Worker renderer %s\n",renderer?renderer:"?");
    if(!renderer || !strstr(renderer,"llvmpipe"))return false;
    GLuint color,depth;
    glGenFramebuffers(1,&target);glBindFramebuffer(GL_FRAMEBUFFER,target);
    glGenTextures(1,&color);glBindTexture(GL_TEXTURE_2D,color);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,640,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
    glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,640,640);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,depth);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}

static size_t sound(const int16_t *samples, size_t frames) {
    if (!frames) return 0;
    size_t kept = frames > AUDIO_CAPACITY ? AUDIO_CAPACITY : frames;
    samples += (frames - kept) * 2;
    pthread_mutex_lock(&phone->lock);
    if (phone->aw - phone->ar + kept > AUDIO_CAPACITY)
        phone->ar = phone->aw + kept - AUDIO_CAPACITY;
    unsigned offset = phone->aw % AUDIO_CAPACITY;
    unsigned first = AUDIO_CAPACITY - offset;
    if (first > kept) first = kept;
    memcpy(phone->pcm + offset, samples, first * 2 * sizeof(*samples));
    memcpy(phone->pcm, samples + first * 2, (kept - first) * 2 * sizeof(*samples));
    phone->aw += kept;
    pthread_mutex_unlock(&phone->lock);
    return frames;
}

int main(int argc, char **argv) {
    if (argc != 4 || prctl(PR_SET_PDEATHSIG, SIGKILL) < 0 || getppid() == 1) return 2;
    system_dir = argv[1];
    int fd = open(getenv("EKA_IPC"), O_RDWR);
    if (fd < 0) return 3;
    phone = mmap(NULL, sizeof *phone, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (phone == MAP_FAILED || !load_profile(argv[3]) || !open_gl()) return 4;
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample_batch(sound);
    retro_set_input_poll(poll);
    retro_set_input_state(input);
    retro_init();
    struct retro_game_info game = {.path = argv[2]};
    if (!retro_load_game(&game) || !hw || !hw->context_reset) return 5;
    hw->context_reset();
    atomic_store(&phone->ready, 1);
    uint64_t next = monotonic_ns();
    while (!atomic_load(&phone->stop)) {
        uint64_t now = monotonic_ns();
        if (now - atomic_load(&phone->heartbeat) > 160000000) {
            /* retro_run stops during a help page or the quick menu. Freeze the
             * whole Symbian guest, including its independent OS/audio threads. */
            atomic_store(&phone->stopped, 1);
            if (!atomic_load(&phone->stop) && monotonic_ns() - atomic_load(&phone->heartbeat) > 160000000)
                raise(SIGSTOP);
            atomic_store(&phone->stopped, 0);
            next = monotonic_ns();
            continue;
        }
        retro_run();
        next += 1000000000 / 60;
        now = monotonic_ns();
        if (next > now) {
            struct timespec deadline = {next / 1000000000, next % 1000000000};
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
        } else if (now - next > 17000000) next = now;
    }
    hw->context_destroy();
    retro_unload_game();
    retro_deinit();
    return 0;
}

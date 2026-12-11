#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "libretro.h"
static const char *path;
static bool env(unsigned cmd,void *arg) {
    if (cmd==RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY) { *(const char **)arg=path; return true; }
    return false;
}
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    path=argv[1];
    retro_set_environment(env);
    retro_init();
    /* Installation has completed synchronously. This one-shot tool never
     * creates a graphics context or starts the guest. The release's teardown
     * assumes those exist. Leave process-owned allocations to the OS. */
    fflush(NULL);
    _Exit(0);
}

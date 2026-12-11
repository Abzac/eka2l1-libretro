/* On-device regression fixture for the actual worker's input dispatcher. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libretro.h"
#include "link.h"
static struct phone_lcd *phone;
#include "input.h"
int check_open(const char *path) { return load_profile(path); }
unsigned check_pad(unsigned pad) { return guest_keys=machine_pad_keys(pad); }
int check_event(unsigned dev,unsigned id) { return input(0,dev,0,id); }

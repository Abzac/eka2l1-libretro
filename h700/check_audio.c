/* Observe the live worker/frontend ring, with no writes to the audio path. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "link.h"
int main(int argc,char **argv) {
    if(argc!=2)return 2;
    int fd=open(argv[1],O_RDWR);
    if(fd<0)return 3;
    struct phone_lcd *p=mmap(NULL,sizeof *p,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(p==MAP_FAILED)return 4;
    unsigned first=0,consumed=0,end=0,read=0,nonzero=0,max=0,last=0;
    for(unsigned n=0;n<151;n++) {
        if(pthread_mutex_lock(&p->lock))return 5;
        end=p->aw;read=p->ar;
        if(!n){first=last=end;consumed=read;}
        if(end-last>AUDIO_CAPACITY)last=end-AUDIO_CAPACITY;
        for(;last!=end;last++) {
            unsigned i=last%AUDIO_CAPACITY;
            int l=abs(p->pcm[i][0]),r=abs(p->pcm[i][1]);
            if(l||r)nonzero++;
            if((unsigned)l>max)max=l;
            if((unsigned)r>max)max=r;
        }
        pthread_mutex_unlock(&p->lock);
        usleep(20000);
    }
    printf("Produced %u, removed from queue %u, non-silent stereo frames %u, peak %u\n",end-first,read-consumed,nonzero,max);
    return nonzero?0:1;
}

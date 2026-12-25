// Feed the real Linux receiver and process callbacks from the native app.
// Limit the stand-in to PipeWire's buffer queue. No socket or camera needed.
#include <pipewire/pipewire.h>
#include <assert.h>
#include <poll.h>
#include <stdio.h>
static struct pw_buffer target;
static struct spa_buffer slot;
static struct spa_data plane;
static struct spa_chunk info;
static unsigned frames;
static struct pw_buffer *test_dequeue(struct pw_stream *unused) {return &target;}
static int test_queue(struct pw_stream *unused, struct pw_buffer *buf) {
    assert(buf==&target && plane.chunk==&info);
    assert(info.stride==2560 && info.size==1280*720*2 && info.offset==0);
    const unsigned char *p=plane.data;
    // Black raw input, red replacement. Any leaking Compare view fails.
    for(size_t i=0;i<info.size;i+=4){
        assert(p[i]>70 && p[i]<150 && p[i+1]<110 && p[i+2]==p[i] && p[i+3]>185);
    }
    frames++;
    return 0;
}
#define pw_stream_dequeue_buffer test_dequeue
#define pw_stream_queue_buffer test_queue
#define main real_main
#include "../native/linux.c"
#undef main
int main(int argc,char **argv){
    assert(argc==5 && atoi(argv[1])==1280 && atoi(argv[2])==720 && atoi(argv[3])==30 && !strcmp(argv[4],"--yuy2"));
    stride=2560; bytes=stride*720;
    latest=calloc(1,bytes);next=malloc(bytes);
    slot.n_datas=1;slot.datas=&plane;target.buffer=&slot;
    plane.chunk=&info;plane.data=malloc(bytes);plane.maxsize=bytes;
    assert(latest && next && plane.data);
    puts("READY");fflush(stdout);
    struct pollfd input={0,POLLIN,0};
    while(poll(&input,1,4000)>0 && (input.revents & POLLIN)){
        unsigned char *shown=latest;
        receive_frame(NULL,0,SPA_IO_IN);
        if(shown!=latest)process(NULL);
    }
    assert(frames>4);
    FILE *result=fopen("output-check.txt","w"); assert(result);
    fprintf(result,"Passed. %u full YUY2 frames carried the processed result.\n",frames);
    fclose(result);
    free(plane.data);free(latest);free(next);return 0;
}

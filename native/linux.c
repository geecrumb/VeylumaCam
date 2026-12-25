// PipeWire virtual video source. The UI sends packed RGB or YUY2 frames on stdin.
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>

static struct pw_main_loop *loop;
static struct pw_stream *stream;
static unsigned char *next, *latest;
static size_t bytes, used;
static int width, height, fps, failed, stride;
static uint64_t seq;
static struct spa_source *timer;

static void state_changed(void *unused, enum pw_stream_state old,
                          enum pw_stream_state state, const char *why) {
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
        fprintf(stderr, "PipeWire: %s\n", why ? why : "Disconnected");
        failed = 1;
        pw_main_loop_quit(loop);
    } else if (state == PW_STREAM_STATE_PAUSED || state == PW_STREAM_STATE_STREAMING) {
        puts("READY");
        fflush(stdout);
    }
}

static void format_changed(void *unused, uint32_t id, const struct spa_pod *param) {
    if (!param || id != SPA_PARAM_Format) return;
    uint8_t mem[512];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(mem,sizeof mem);
    const struct spa_pod *params[] = {
        spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
            SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4,2,16),
            SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
            SPA_PARAM_BUFFERS_size, SPA_POD_Int((int)bytes),
            SPA_PARAM_BUFFERS_stride, SPA_POD_Int(stride)),
        spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
            SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
            SPA_PARAM_META_size, SPA_POD_Int(sizeof(struct spa_meta_header)))
    };
    pw_stream_update_params(stream,params,2);
}

static void process(void *unused) {
    struct pw_buffer *out = pw_stream_dequeue_buffer(stream);
    if (!out) return;
    struct spa_data *data = &out->buffer->datas[0];
    data->chunk->size = 0;
    if (data->data && data->maxsize >= bytes) {
        struct spa_meta_header *h = spa_buffer_find_meta_data(out->buffer, SPA_META_Header, sizeof(*h));
        if (h) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC,&now);
            h->flags=0; h->offset=0; h->seq=seq++;
            h->pts=(int64_t)now.tv_sec*1000000000+now.tv_nsec; h->dts_offset=0;
        }
        data->chunk->flags=0;
        memcpy(data->data, latest, bytes);
        data->chunk->offset = 0;
        data->chunk->stride = stride;
        data->chunk->size = bytes;
        out->size = 1;
    }
    pw_stream_queue_buffer(stream,out);
}

static void tick(void *unused, uint64_t count) {
    if (pw_stream_get_state(stream,NULL) == PW_STREAM_STATE_STREAMING)
        pw_stream_trigger_process(stream);
}

static void receive_frame(void *unused, int fd, uint32_t mask) {
    ssize_t n = read(fd,next+used,bytes-used);
    if (!n || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        pw_main_loop_quit(loop);
    } else if (n > 0) {
        used += n;
        if (used == bytes) {
            unsigned char *old = latest;
            latest = next;
            next = old;
            used = 0;
        }
    }
}

int main(int argc, char **argv) {
    int yuy2=argc==5 && strcmp(argv[4],"--yuy2")==0;
    if (argc != 4 && !yuy2) return 2;
    width = atoi(argv[1]); height = atoi(argv[2]); fps = atoi(argv[3]);
    if (width < 1 || width > 4096 || height < 1 || height > 2160 || fps < 2 || fps > 120) return 2;
    if (yuy2 && (width & 1)) return 2;
    stride=width*(yuy2?2:3);
    bytes = stride*height;
    latest = calloc(1,bytes); next = malloc(bytes);
    if (!latest || !next) return 2;
    if(yuy2) for(size_t i=0;i<bytes;i+=2){latest[i]=16;latest[i+1]=128;}
    pw_init(NULL,NULL);
    loop = pw_main_loop_new(NULL);
    if (!loop) return 1;
    struct pw_loop *l = pw_main_loop_get_loop(loop);
    static const struct pw_stream_events events = {
        PW_VERSION_STREAM_EVENTS, .state_changed = state_changed,
        .param_changed = format_changed, .process = process
    };
    stream = pw_stream_new_simple(l,"VeylumaCam",pw_properties_new(
        PW_KEY_MEDIA_TYPE,"Video", PW_KEY_MEDIA_CLASS,"Video/Source",
        PW_KEY_NODE_NAME,"veylumacam", PW_KEY_NODE_DESCRIPTION,"VeylumaCam",
        PW_KEY_NODE_VIRTUAL,"true", PW_KEY_MEDIA_ROLE,"Camera", NULL),&events,NULL);
    if (!stream) return 1;
    uint8_t mem[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(mem,sizeof mem);
    const struct spa_pod *fmt = spa_format_video_raw_build(&b,SPA_PARAM_EnumFormat,
        &SPA_VIDEO_INFO_RAW_INIT(.format = yuy2 ? SPA_VIDEO_FORMAT_YUY2 : SPA_VIDEO_FORMAT_RGB,
        .size = SPA_RECTANGLE(width,height), .framerate = SPA_FRACTION(fps,1)));
    if (pw_stream_connect(stream,PW_DIRECTION_OUTPUT,PW_ID_ANY,
        PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_MAP_BUFFERS, &fmt,1) < 0) return 1;
    struct spa_source *input = pw_loop_add_io(l,0,SPA_IO_IN|SPA_IO_HUP|SPA_IO_ERR,false,receive_frame,NULL);
    timer = pw_loop_add_timer(l,tick,NULL);
    struct timespec interval = {0,1000000000L/fps};
    pw_loop_update_timer(l,timer,&interval,&interval,false);
    pw_main_loop_run(loop);
    pw_loop_destroy_source(l,input);
    pw_loop_destroy_source(l,timer);
    pw_stream_destroy(stream);
    pw_main_loop_destroy(loop);
    pw_deinit();
    free(latest); free(next);
    return failed;
}

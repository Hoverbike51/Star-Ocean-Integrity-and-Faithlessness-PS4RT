/* Exercise the real output path with SDL queues but no physical audio device.
   The virtual clock makes pause recovery and grouped ports deterministic. */
#include <assert.h>
#include <time.h>
#include <stdint.h>
static uint64_t test_now=1000000000u;
static uint32_t test_speed=1;
static int test_clock(clockid_t clock, struct timespec *t) {
    (void)clock; t->tv_sec=(time_t)(test_now/1000000000u);
    t->tv_nsec=(long)(test_now%1000000000u); return 0;
}
#define clock_gettime test_clock
#include "../src/runtime_audio.c"
#undef clock_gettime

int runtime_pause_gate(void) { return 0; }
uint32_t ps4rtgpu_speed(void) { return test_speed; }
void compat_sleep_ns(uint64_t ns) { test_now+=ns; }
uintptr_t runtime_lookup(const RuntimeExport *table, size_t count, const char *nid) {
    for (size_t i=0;i<count;++i) if (!strcmp(table[i].name,nid)) return (uintptr_t)table[i].function;
    return 0;
}
static Port *make_port(int id, int channels, int floating, int downmix) {
    Port *p=&ports[id]; memset(p,0,sizeof(*p));
    p->used=1; p->frames=256; p->channels=channels; p->is_float=floating;
    p->sample_bytes=floating?4:2; p->downmix=downmix;
    for (int i=0;i<8;++i) p->volume[i]=VOLUME_0DB;
    assert(!pthread_mutex_init(&p->lock,NULL));
    SDL_AudioSpec spec={floating?SDL_AUDIO_F32:SDL_AUDIO_S16,downmix?2:channels,48000};
    p->stream=SDL_CreateAudioStream(&spec,&spec); assert(p->stream); return p;
}
int main(void) {
    const int32_t handle=0x20000000;
    int16_t pcm[256*8]={0};
    Port *p=make_port(0,2,0,0);
    const int bytes=256*2*2;
    for (int n=0;n<8;++n) assert(audio_output(handle,pcm)==512);
    assert(p->recovery_resets==0 && SDL_GetAudioStreamQueued(p->stream)>4*bytes);
    p->adjust_ns=12345; p->window_count=12; p->window_min=99999;
    test_now+=30000000000ull; /* 30-second interruption */
    assert(audio_output(handle,pcm)==512);
    assert(p->recovery_resets==1 && !p->recovery_failures);
    assert(SDL_GetAudioStreamQueued(p->stream)==2*bytes);
    assert(p->adjust_ns==0 && p->window_count==1);
    uint64_t deadline=p->next_deadline_ns;
    assert(audio_output(handle,pcm)==512 && test_now==deadline);
    assert(p->recovery_resets==1);
    test_now+=100000000; /* short stall must preserve the queue */
    int queued=SDL_GetAudioStreamQueued(p->stream);
    assert(audio_output(handle,pcm)==512);
    assert(p->recovery_resets==1 && SDL_GetAudioStreamQueued(p->stream)==queued+bytes);
    /* Only the first grouped port paces, but every port must recover. */
    Port *other=make_port(1,2,0,0);
    OutputParam outputs[2]={{handle,pcm},{handle+1,pcm}};
    for (int n=0;n<5;++n) assert(audio_outputs(outputs,2)==512);
    test_now+=3600000000000ull; /* suspend-sized gap */
    assert(audio_outputs(outputs,2)==512);
    assert(p->recovery_resets==2 && other->recovery_resets==1);
    assert(SDL_GetAudioStreamQueued(other->stream)==2*bytes);
    /* Null outputs report a timestamp but must not hide an interruption in PCM. */
    queued=SDL_GetAudioStreamQueued(p->stream);
    test_now+=1000000000u; assert(audio_output(handle,NULL)==0);
    assert(p->recovery_resets==2 && SDL_GetAudioStreamQueued(p->stream)==queued);
    uint64_t last_output_us=0;
    assert(audio_last_time(handle,&last_output_us)==0 && last_output_us==test_now/1000);
    test_now+=100000000; assert(audio_output(handle,NULL)==0);
    assert(audio_output(handle,pcm)==512);
    assert(p->recovery_resets==3 && !p->recovery_failures);
    assert(SDL_GetAudioStreamQueued(p->stream)==2*bytes);
    /* Fast-forward stays silent. */
    test_speed=2; assert(audio_output(handle,pcm)==512);
    assert(SDL_GetAudioStreamQueued(p->stream)==0);
    test_speed=1; assert(audio_output(handle,pcm)==512);
    assert(SDL_GetAudioStreamQueued(p->stream)==2*bytes);
    assert(audio_close(handle)==0 && audio_close(handle+1)==0);
    assert(!pthread_mutex_destroy(&p->lock));
    assert(!pthread_mutex_destroy(&other->lock));
    /* Multichannel float/downmix keeps its byte count across recovery. */
    float surround[256*8]={0}; p=make_port(0,8,1,1);
    assert(audio_output(handle,surround)==2048);
    test_now+=1000000000u; assert(audio_output(handle,surround)==2048);
    assert(p->recovery_resets==1 && SDL_GetAudioStreamQueued(p->stream)==256*2*4*2);
    SDL_DestroyAudioStream(p->stream); p->stream=NULL;
    test_now+=1000000000u; assert(audio_output(handle,surround)==2048);
    assert(p->recovery_resets==2); /* timer-only port also resumes cadence */
    deadline=p->next_deadline_ns; assert(audio_output(handle,surround)==2048 && test_now==deadline);
    assert(audio_close(handle)==0);
    assert(!pthread_mutex_destroy(&p->lock));
    puts("Audio: normal cadence, short stalls, long pauses, grouped ports, speed and downmix passed");
    return 0;
}

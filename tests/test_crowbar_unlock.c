#include "../src/runtime_services.c"
#include <assert.h>

/* Unrelated guest services must never run in this adapter-only regression. */
uintptr_t runtime_lookup(const RuntimeExport *t,size_t n,const char *s){abort();}
int64_t runtime_file_open(const char *p,int f,int m){abort();}
int64_t runtime_file_read(int f,void *p,uint64_t n){abort();}
int64_t runtime_file_close(int f){abort();}
long compat_utc_offset(time_t t){abort();}
void compat_sleep_ns(uint64_t n){abort();}
int runtime_savedata_icon(int32_t u,const char *d,char *p,size_t n){abort();}
int runtime_savedata_param(int32_t u,const char *d,void *p){abort();}
int ps4rtgpu_choice_begin(const char *t,const char *const *i,const char *const *im,int n,int f){abort();}
int ps4rtgpu_choice_poll(void){abort();}
int ps4rtgpu_text_input_begin(const char *t,const char *p){abort();}
int ps4rtgpu_text_input_poll(char *p,uint64_t n){abort();}
static unsigned achievement_notices;
void ps4rtgpu_trophy_unlocked(int32_t id){assert(id==1);++achievement_notices;}

int main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    assert(!GetEnvironmentVariableW(L"SO5_ACHIEVEMENTS_FILE",NULL,0) ||
           SetEnvironmentVariableW(L"SO5_ACHIEVEMENTS_FILE",NULL));
    (void)SetEnvironmentVariableW(L"SO5_TROPHY_COUNT",NULL);
    (void)SetEnvironmentVariableW(L"SO5_TROPHY_MANUAL_IDS",NULL);
    (void)SetEnvironmentVariableW(L"SO5_TROPHY_PORTABLE_FILE",NULL);
    (void)SetEnvironmentVariableW(L"SO5_TROPHY_GRANTED_FILE",NULL);
    char temp[MAX_PATH],path[MAX_PATH];assert(GetTempPathA(sizeof(temp),temp));
    assert(GetTempFileNameA(temp,"cbr",0,path));assert(_putenv_s("PS4RT_TROPHY_FILE",path)==0);
    FILE *out=fopen(path,"wb");assert(out);fputs("malformed-json\n",out);fclose(out);
    int actual=runtime_crowbar_unlock(1);
    printf("Crowbar unlock with malformed journal: %d (expected refusal)\n",actual);
    assert(actual!=0);
    // The game's guest-facing success contract must remain unchanged.
    int32_t platinum=17;assert(trophy_unlock(0,0,1,&platinum)==0&&platinum==-1);
    assert(DeleteFileA(path));
    assert(runtime_crowbar_unlock(1)==0);assert(runtime_crowbar_unlock(1)==0);
    FILE *in=fopen(path,"rb");assert(in);char body[512]={0};fread(body,1,sizeof(body)-1,in);fclose(in);
    assert(strstr(body,"\"001\""));assert(DeleteFileA(path));
    assert(_putenv_s("PS4RT_TROPHY_FILE","")==0);assert(runtime_crowbar_unlock(1)!=0);
    assert(runtime_crowbar_unlock(-1)!=0&&runtime_crowbar_unlock(128)!=0);
    assert(achievement_notices==0);
    /* The actual SO5 guest service uses protected natural provenance only for
       the validated local title. Crowbar remains a separate generic writer. */
    assert(_putenv_s("SO5_ACHIEVEMENTS_FILE",path)==0);
    assert(SetEnvironmentVariableW(L"SO5_TROPHY_COUNT",L"41"));
    assert(trophy_unlock(0,0,1,&platinum)==0 && achievement_notices==1 && platinum==-1);
    TrophyJournal stored,again;int protected_format=0;
    wchar_t journal[MAX_PATH];assert(MultiByteToWideChar(CP_ACP,0,path,-1,journal,MAX_PATH));
    assert(trophy_journal_read(journal,&stored,&protected_format)==TROPHY_FILE_UNCHANGED&&protected_format);
    assert(stored.natural[1][0]&&!stored.authorized[1][0]&&!stored.legacy[1][0]);
    assert(!trophy_journal_all_natural(&stored));
    assert(trophy_unlock(0,0,1,&platinum)==0 && achievement_notices==1);
    assert(trophy_journal_read(journal,&again,NULL)==TROPHY_FILE_UNCHANGED&&!memcmp(&stored,&again,sizeof(stored)));
    char protected_body[SO5_TROPHY_JOURNAL_MAX+1]={0};
    in=fopen(path,"rb");assert(in);
    size_t protected_bytes=fread(protected_body,1,sizeof(protected_body)-1,in);assert(!ferror(in));fclose(in);
    assert(protected_bytes>512&&strstr(protected_body,"so5-unlocked-protected")&&!strstr(protected_body,"\"001\""));
    /* Even explicitly aimed at the protected fixture, the generic adapter
       cannot insert an unverified debug unlock as natural gameplay. */
    assert(_putenv_s("PS4RT_TROPHY_FILE",path)==0);
    assert(runtime_crowbar_unlock(2)!=0);
    assert(trophy_journal_read(journal,&again,NULL)==TROPHY_FILE_UNCHANGED&&!memcmp(&stored,&again,sizeof(stored)));
    char protected_marker[MAX_PATH+16];
    snprintf(protected_marker,sizeof(protected_marker),"%s.protected",path);
    assert(DeleteFileA(path)&&DeleteFileA(protected_marker));
    assert(_putenv_s("PS4RT_TROPHY_FILE","")==0);
    assert(_putenv_s("SO5_ACHIEVEMENTS_FILE","")==0);
    assert(SetEnvironmentVariableW(L"SO5_TROPHY_COUNT",NULL));
    puts("Crowbar generic persistence, protected SO5 provenance, duplicate and unchanged guest API PASS");
    return 0;
}

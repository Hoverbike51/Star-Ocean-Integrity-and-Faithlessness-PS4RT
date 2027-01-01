/* Disposable Windows files only. No game data or player saves are opened. */
#include "../src/runtime_trophy_file.h"
#include <assert.h>

static void put(const wchar_t *path,const char *body) {
    FILE *f=_wfopen(path,L"wb"); assert(f);
    assert(fwrite(body,1,strlen(body),f)==strlen(body)); assert(!fclose(f));
}
static size_t read_body(const wchar_t *path,char *body,size_t capacity) {
    FILE *f=_wfopen(path,L"rb"); assert(f);
    size_t n=fread(body,1,capacity-1,f); assert(!ferror(f)); assert(!fclose(f)); body[n]=0; return n;
}
int main(void) {
    char saved[128][21];
    const char *valid=" { \"unlocked\" : { \"001\" : \"2026-11-05T20:00:00Z\", \"127\":\"2026-11-05T21:00:00Z\" } } \n";
    assert(trophy_file_parse(valid,strlen(valid),saved));
    assert(!strcmp(saved[1],"2026-11-05T20:00:00Z") && saved[127][0]);
    const char *compact="{\"unlocked\":{\"001\":\"2026-11-05T20:00:00Z\"}}";
    /* Each truncated prefix must fail, including a buffer with no terminator. */
    for (size_t n=0;n<strlen(compact);++n) assert(!trophy_file_parse(compact,n,saved));
    const char *bad[]={"", "{}", "{\"unlocked\":{},\"other\":1}",
        "{\"unlocked\":{\"128\":\"2026-11-05T20:00:00Z\"}}",
        "{\"unlocked\":{\"001\":\"2026-11-05T20:00:00Z\",\"001\":\"2026-11-05T20:00:00Z\"}}",
        "{\"unlocked\":{\"001\":\"2026-99-05T20:00:00Z\"}}",
        "{\"unlocked\":{\"001\":\"2026-11-05T20:00:00Z \"}}",
        "{\"unlocked\":{\"001 \":\"2026-11-05T20:00:00Z\"}}",
        "{\"unlocked\":{}} trailing"};
    for (unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i) assert(!trophy_file_parse(bad[i],strlen(bad[i]),saved));

    wchar_t temporary[MAX_PATH],directory[MAX_PATH],path[MAX_PATH+64],lock_path[MAX_PATH+96];
    assert(GetTempPathW(MAX_PATH,temporary));
    assert(GetTempFileNameW(temporary,L"s5t",0,directory));
    assert(DeleteFileW(directory) && CreateDirectoryW(directory,NULL));
    swprintf(path,MAX_PATH+64,L"%ls\\trophies-\x65e5\x672c.json",directory);
    assert(SetEnvironmentVariableW(L"PS4RT_TROPHY_FILE",NULL));
    assert(trophy_file_note(1)==TROPHY_FILE_SKIPPED);
    assert(SetEnvironmentVariableW(L"PS4RT_TROPHY_FILE",path));
    assert(trophy_file_note(-1)==TROPHY_FILE_SKIPPED && trophy_file_note(128)==TROPHY_FILE_SKIPPED);
    assert(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
    put(path,valid);
    assert(trophy_file_note(2)==TROPHY_FILE_SAVED);
    char before[16385],after[16385]; size_t n=read_body(path,before,sizeof(before));
    assert(trophy_file_parse(before,n,saved) && saved[2][0]);
    assert(!strcmp(saved[1],"2026-11-05T20:00:00Z"));
    assert(trophy_file_note(1)==TROPHY_FILE_UNCHANGED);
    assert(read_body(path,after,sizeof(after))==n && !memcmp(before,after,n));
    char earlier[128][21];
    const char *legacy="{\"unlocked\":{\"001\":\"2025-11-05T20:00:00Z\",\"003\":\"2025-11-06T20:00:00Z\"}}";
    assert(trophy_file_parse(legacy,strlen(legacy),earlier));
    assert(trophy_file_merge(path,earlier)==TROPHY_FILE_SAVED);
    assert(trophy_file_read(path,saved)==TROPHY_FILE_UNCHANGED);
    assert(!strcmp(saved[1],"2026-11-05T20:00:00Z") && !strcmp(saved[3],"2025-11-06T20:00:00Z"));
    assert(trophy_file_merge(path,earlier)==TROPHY_FILE_UNCHANGED);
    for (int id=0;id<128;++id) {
        enum TrophyFileResult r=trophy_file_note(id);
        assert(r==TROPHY_FILE_SAVED || r==TROPHY_FILE_UNCHANGED);
    }
    n=read_body(path,before,sizeof(before)); assert(trophy_file_parse(before,n,saved));
    for (int id=0;id<128;++id) assert(saved[id][0]);
    assert(DeleteFileW(path));
    assert(trophy_file_note(7)==TROPHY_FILE_SAVED); /* New journal. */
    put(path,"{\"unlocked\":{\"001\":\"truncated");
    n=read_body(path,before,sizeof(before));
    assert(trophy_file_note(8)==TROPHY_FILE_INVALID);
    assert(read_body(path,after,sizeof(after))==n && !memcmp(before,after,n));
    put(path,"{\"unlocked\":{}}");
    swprintf(lock_path,MAX_PATH+96,L"%ls.so5-trophy.lock",path);
    HANDLE lock=CreateFileW(lock_path,GENERIC_READ|GENERIC_WRITE|DELETE,0,NULL,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL); assert(lock!=INVALID_HANDLE_VALUE);
    assert(trophy_file_note(9)==TROPHY_FILE_BUSY); assert(CloseHandle(lock));
    HANDLE held=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(held!=INVALID_HANDLE_VALUE);
    assert(trophy_file_note(9)==TROPHY_FILE_IO_ERROR); /* Atomic replace denied; keep original. */
    assert(CloseHandle(held));
    read_body(path,after,sizeof(after)); assert(!strcmp(after,"{\"unlocked\":{}}"));
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_READONLY));
    assert(trophy_file_note(9)==TROPHY_FILE_IO_ERROR);
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_NORMAL));
    read_body(path,after,sizeof(after)); assert(!strcmp(after,"{\"unlocked\":{}}"));
    assert(trophy_file_note(2)==TROPHY_FILE_SAVED);
    assert(trophy_file_note(3)==TROPHY_FILE_SAVED);
    unsigned char remove[128]={0};remove[2]=1;
    assert(trophy_file_remove(path,remove)==TROPHY_FILE_SAVED);
    assert(trophy_file_read(path,saved)==TROPHY_FILE_UNCHANGED && !saved[2][0] && saved[3][0]);
    assert(trophy_file_remove(path,remove)==TROPHY_FILE_UNCHANGED);
    assert(trophy_file_note(2)==TROPHY_FILE_SAVED);
    unsigned char manual[128];
    assert(trophy_manual_ids(L"1,2,40",manual) && manual[1] && manual[2] && manual[40]);
    assert(!trophy_manual_ids(L"1,1",manual) && !manual[1]);
    assert(!trophy_manual_ids(L"0,1",manual) && !manual[1]);
    assert(!trophy_manual_ids(L"1,",manual) && !manual[1]);
    char genuine[128][21]={{0}},granted[128][21]={{0}},effective[128][21];
    for(unsigned i=1;i<=40;++i)strcpy(i%2?genuine[i]:granted[i],"2026-11-05T20:00:00Z");
    assert(trophy_local_state(genuine,granted,effective) && effective[0][0]);
    memset(genuine[1],0,21);
    assert(!trophy_local_state(genuine,granted,effective) && !effective[0][0] && !effective[1][0]);
    char portable[128][21]={{0}};
    for(unsigned i=0;i<128;++i)strcpy(portable[i],"2025-01-01T10:00:00Z");
    trophy_portable_overlay(effective,portable);
    assert(!effective[0][0] && !effective[41][0] && !effective[127][0]);
    assert(!strcmp(effective[1],portable[1]) && !strcmp(effective[2],granted[2]));
    assert(!trophy_local_state(genuine,granted,effective) && !effective[0][0] && !effective[1][0]);
    assert(DeleteFileW(path));

    /* Unified protected journal and non-authoritative legacy migration. */
    wchar_t protected_path[MAX_PATH+64],backup_path[MAX_PATH+96],marker_path[MAX_PATH+96];
    swprintf(protected_path,MAX_PATH+64,L"%ls\\unlocked.json",directory);
    swprintf(backup_path,MAX_PATH+96,L"%ls.legacy.bak",protected_path);
    swprintf(marker_path,MAX_PATH+96,L"%ls.protected",protected_path);
    const char* old="{\"unlocked\":{\"000\":\"2025-01-01T10:00:00Z\",\"001\":\"2025-01-01T10:00:00Z\"}}";
    put(protected_path,old);
    TrophyJournal journal;int protected_format=-1;
    assert(trophy_journal_read(protected_path,&journal,&protected_format)==TROPHY_FILE_UNCHANGED&&!protected_format);
    assert(journal.legacy[0][0]&&journal.legacy[1][0]&&!journal.natural[1][0]&&!journal.authorized[1][0]);
    assert(!trophy_journal_qualified(&journal,effective,1)&&effective[0][0]&&!trophy_journal_all_natural(&journal));
    memset(genuine,0,sizeof(genuine));memset(granted,0,sizeof(granted));memset(portable,0,sizeof(portable));
    strcpy(genuine[7],"2026-11-05T20:00:00Z");
    strcpy(granted[3],"2026-11-05T20:00:00Z");
    strcpy(portable[2],"2025-01-01T10:00:00Z");
    /* An interrupted previous attempt with exact backup is safe to resume. */
    assert(trophy_journal_backup(protected_path,backup_path));
    assert(trophy_journal_update(protected_path,genuine,granted,portable,NULL,1)==TROPHY_FILE_SAVED);
    assert(trophy_journal_read(protected_path,&journal,&protected_format)==TROPHY_FILE_UNCHANGED&&protected_format);
    assert(journal.natural[7][0]&&journal.authorized[3][0]&&journal.legacy[0][0]&&journal.legacy[1][0]&&journal.legacy[2][0]);
    assert(!journal.natural[1][0]&&!journal.authorized[2][0]&&journal.legacy_grants_migrated);
    assert(read_body(backup_path,after,sizeof(after))==strlen(old)&&!strcmp(after,old));
    assert(GetFileAttributesW(marker_path)!=INVALID_FILE_ATTRIBUTES);
    char encrypted[SO5_TROPHY_JOURNAL_MAX+1],damaged[SO5_TROPHY_JOURNAL_MAX+1];
    size_t encrypted_n=read_body(protected_path,encrypted,sizeof(encrypted));
    assert(encrypted_n>strlen(old)&&strstr(encrypted,"so5-unlocked-protected")&&!strstr(encrypted,"2026-11-05T20:00:00Z"));
    memcpy(damaged,encrypted,encrypted_n+1);
    /* Change a character well inside the protected payload; integrity fails. */
    damaged[encrypted_n/2]=damaged[encrypted_n/2]=='A'?'B':'A';put(protected_path,damaged);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_INVALID);
    assert(trophy_journal_update(protected_path,genuine,granted,portable,NULL,1)==TROPHY_FILE_INVALID);
    assert(read_body(protected_path,encrypted,sizeof(encrypted))==encrypted_n&&!strcmp(encrypted,damaged));
    damaged[encrypted_n/2]=damaged[encrypted_n/2]=='A'?'B':'A';
    /* Save a separate verified copy before subsequent corruption trials. */
    put(protected_path,old);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_INVALID);
    assert(trophy_journal_update(protected_path,genuine,granted,portable,NULL,1)==TROPHY_FILE_INVALID);
    assert(read_body(protected_path,after,sizeof(after))==strlen(old)&&!strcmp(after,old));
    /* Recreate the isolated fixture from its known valid backup and inputs;
       never remove this marker in real migration code. */
    assert(DeleteFileW(marker_path));
    assert(trophy_journal_update(protected_path,genuine,granted,portable,NULL,1)==TROPHY_FILE_SAVED);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_UNCHANGED);
    strcpy(portable[4],"2025-01-01T10:00:00Z");
    assert(trophy_journal_update(protected_path,NULL,NULL,portable,NULL,1)==TROPHY_FILE_UNCHANGED);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_UNCHANGED&&!journal.legacy[4][0]);
    memset(remove,0,sizeof(remove));remove[1]=remove[2]=remove[3]=remove[7]=remove[0]=1;
    assert(trophy_journal_update(protected_path,NULL,NULL,NULL,remove,0)==TROPHY_FILE_SAVED);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_UNCHANGED);
    assert(!journal.natural[7][0]&&!journal.authorized[3][0]&&!journal.legacy[1][0]&&!journal.legacy[0][0]);
    assert(trophy_journal_update(protected_path,NULL,NULL,portable,NULL,1)==TROPHY_FILE_UNCHANGED);
    assert(trophy_journal_update(protected_path,genuine,NULL,NULL,NULL,0)==TROPHY_FILE_SAVED);
    assert(trophy_journal_read(protected_path,&journal,NULL)==TROPHY_FILE_UNCHANGED&&journal.natural[7][0]);
    memset(&journal,0,sizeof(journal));
    for(unsigned id=1;id<=40;++id)strcpy(journal.legacy[id],"2025-01-01T10:00:00Z");
    assert(!trophy_journal_qualified(&journal,effective,0)&&!effective[0][0]&&!trophy_journal_all_natural(&journal));
    for(unsigned id=1;id<=40;++id)strcpy(id%2?journal.natural[id]:journal.authorized[id],"2026-11-05T20:00:00Z");
    assert(trophy_journal_qualified(&journal,effective,0)&&effective[0][0]&&!trophy_journal_all_natural(&journal));
    for(unsigned id=1;id<=40;++id)strcpy(journal.natural[id],"2026-11-05T20:00:00Z");
    assert(trophy_journal_all_natural(&journal)&&trophy_journal_qualified(&journal,effective,0));
    assert(DeleteFileW(protected_path)&&DeleteFileW(marker_path)&&DeleteFileW(backup_path));

    /* Pending rename: no loss, no overwrite of historical backup, idempotent. */
    wchar_t oldPending[MAX_PATH+96],newPending[MAX_PATH+96],pendingBackup[MAX_PATH+96],alternateBackup[MAX_PATH+96];
    swprintf(oldPending,MAX_PATH+96,L"%ls\\pending-grants.json",directory);
    swprintf(newPending,MAX_PATH+96,L"%ls\\pending-trophy.json",directory);
    swprintf(pendingBackup,MAX_PATH+96,L"%ls\\pending-grants.json.legacy.bak",directory);
    swprintf(alternateBackup,MAX_PATH+96,L"%ls\\pending-grants.json.legacy-2.bak",directory);
    const char* oldQueue="{\"unlocked\":{\"003\":\"2025-01-01T10:00:00Z\"}}";
    const char* newQueue="{\"unlocked\":{\"007\":\"2026-01-01T10:00:00Z\"}}";
    put(oldPending,oldQueue);put(newPending,newQueue);
    assert(trophy_pending_migrate(oldPending,newPending,pendingBackup));
    assert(GetFileAttributesW(oldPending)==INVALID_FILE_ATTRIBUTES);
    assert(trophy_file_read(newPending,saved)==TROPHY_FILE_UNCHANGED&&saved[3][0]&&saved[7][0]);
    assert(read_body(pendingBackup,after,sizeof(after))==strlen(oldQueue)&&!strcmp(after,oldQueue));
    assert(trophy_pending_migrate(oldPending,newPending,pendingBackup));
    const char* restoredQueue="{\"unlocked\":{\"009\":\"2026-01-01T10:00:00Z\"}}";
    put(oldPending,restoredQueue);
    assert(!trophy_pending_migrate(oldPending,newPending,pendingBackup));
    assert(read_body(oldPending,after,sizeof(after))==strlen(restoredQueue)&&!strcmp(after,restoredQueue));
    assert(trophy_pending_migrate(oldPending,newPending,alternateBackup));
    assert(trophy_file_read(newPending,saved)==TROPHY_FILE_UNCHANGED&&saved[3][0]&&saved[7][0]&&saved[9][0]);
    assert(read_body(pendingBackup,after,sizeof(after))==strlen(oldQueue)&&!strcmp(after,oldQueue));
    assert(DeleteFileW(newPending)&&DeleteFileW(pendingBackup)&&DeleteFileW(alternateBackup));
    /* All temporary and lock files must have been removed. */
    assert(RemoveDirectoryW(directory));
    assert(SetEnvironmentVariableW(L"PS4RT_TROPHY_FILE",NULL));
    puts("PASS: journal schema, truncation, UTC first-unlock preservation, all IDs, Unicode paths, locks and atomic failure");
    return 0;
}

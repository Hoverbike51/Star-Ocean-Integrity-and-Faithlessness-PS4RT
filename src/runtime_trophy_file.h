#ifndef PS4RT_RUNTIME_TROPHY_FILE_H
#define PS4RT_RUNTIME_TROPHY_FILE_H

/* Optional local trophy journal. Based on shinseiryuu's PR #1:
 * https://github.com/Hoverbike51/Star-Ocean-Integrity-and-Faithlessness-PS4RT/pull/1
 * Preserve the interoperable {"unlocked":{"001":"UTC timestamp"}} format.
 * This host-only helper does not implement PSN or change guest trophy answers. */
#include <windows.h>
#include <wincrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum TrophyFileResult { TROPHY_FILE_SKIPPED, TROPHY_FILE_UNCHANGED,
    TROPHY_FILE_SAVED, TROPHY_FILE_BUSY, TROPHY_FILE_INVALID, TROPHY_FILE_IO_ERROR };
typedef struct { const char *at, *end; } TrophyJson;

static void trophy_json_space(TrophyJson *j) {
    while (j->at<j->end && (*j->at==' ' || *j->at=='\t' || *j->at=='\r' || *j->at=='\n')) ++j->at;
}
static int trophy_json_take(TrophyJson *j,char c) {
    trophy_json_space(j);
    if (j->at==j->end || *j->at!=c) return 0;
    ++j->at; return 1;
}
static int trophy_json_literal(TrophyJson *j,const char *s) {
    trophy_json_space(j); size_t n=strlen(s);
    if ((size_t)(j->end-j->at)<n || memcmp(j->at,s,n)) return 0;
    j->at+=n; return 1;
}
static int trophy_timestamp_valid(const char *s) {
    for (unsigned i=0;i<20;++i) {
        char separator=i==4 || i==7?'-':i==10?'T':i==13 || i==16?':':i==19?'Z':0;
        if (separator ? s[i]!=separator : s[i]<'0' || s[i]>'9') return 0;
    }
    unsigned month=(s[5]-'0')*10+s[6]-'0',day=(s[8]-'0')*10+s[9]-'0';
    unsigned hour=(s[11]-'0')*10+s[12]-'0',minute=(s[14]-'0')*10+s[15]-'0';
    unsigned second=(s[17]-'0')*10+s[18]-'0';
    return month>=1 && month<=12 && day>=1 && day<=31 && hour<24 && minute<60 && second<=60;
}
/* Deliberately accept only the documented journal schema, including whitespace.
 * Reject truncated/oversized/foreign documents instead of silently overwriting them. */
static int trophy_file_parse(const char *body,size_t length,char saved[128][21]) {
    TrophyJson j={body,body+length}; memset(saved,0,128*21);
    if (!trophy_json_take(&j,'{') || !trophy_json_literal(&j,"\"unlocked\"") ||
        !trophy_json_take(&j,':') || !trophy_json_take(&j,'{')) return 0;
    trophy_json_space(&j);
    if (j.at<j.end && *j.at!='}') for (;;) {
        if (!trophy_json_take(&j,'"') || j.end-j.at<4) return 0;
        unsigned id=0;
        for (unsigned i=0;i<3;++i) {
            if (*j.at<'0' || *j.at>'9') return 0;
            id=id*10+(unsigned)(*j.at++-'0');
        }
        if (id>=128 || saved[id][0] || *j.at++!='"' ||
            !trophy_json_take(&j,':') || !trophy_json_take(&j,'"') || j.end-j.at<21 ||
            !trophy_timestamp_valid(j.at)) return 0;
        memcpy(saved[id],j.at,20); j.at+=20;
        if (*j.at++!='"') return 0;
        trophy_json_space(&j);
        if (j.at==j.end) return 0;
        if (*j.at=='}') break;
        if (!trophy_json_take(&j,',')) return 0;
    }
    if (!trophy_json_take(&j,'}') || !trophy_json_take(&j,'}')) return 0;
    trophy_json_space(&j); return j.at==j.end;
}

static inline enum TrophyFileResult trophy_file_read(const wchar_t *path, char saved[128][21]) {
    memset(saved,0,128*21);
    if (!path || !*path) return TROPHY_FILE_SKIPPED;
    HANDLE input=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                             OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (input==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        return (error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND)
            ? TROPHY_FILE_SKIPPED : TROPHY_FILE_IO_ERROR;
    }
    char body[16384];
    LARGE_INTEGER size;
    DWORD read=0;
    int stat_ok=GetFileSizeEx(input,&size);
    int sized=stat_ok && size.QuadPart>0 && size.QuadPart<=(LONGLONG)sizeof(body);
    int complete=sized && ReadFile(input,body,(DWORD)size.QuadPart,&read,NULL) && read==size.QuadPart;
    CloseHandle(input);
    if (!stat_ok || (sized && !complete)) return TROPHY_FILE_IO_ERROR;
    if (!complete || !trophy_file_parse(body,read,saved)) {
        memset(saved,0,128*21);
        return TROPHY_FILE_INVALID;
    }
    return TROPHY_FILE_UNCHANGED;
}

static inline enum TrophyFileResult trophy_file_update(const wchar_t *environment, char incoming[128][21], const unsigned char remove[128]) {
    if (!environment || !*environment) return TROPHY_FILE_SKIPPED;
    for (unsigned id=0;id<128;++id)
        if (incoming[id][0] && ((remove && remove[id]) || incoming[id][20] || !trophy_timestamp_valid(incoming[id])))
            return TROPHY_FILE_INVALID;
    DWORD required=GetFullPathNameW(environment,0,NULL,NULL);
    wchar_t *path=required && required<=32700?(wchar_t*)calloc(required,sizeof(wchar_t)):NULL;
    DWORD got=path?GetFullPathNameW(environment,required,path,NULL):0;
    if (!got || got>=required) { free(path); return TROPHY_FILE_IO_ERROR; }
    wchar_t *sidecar=(wchar_t*)calloc(required+64,sizeof(wchar_t));
    if (!sidecar) { free(path); return TROPHY_FILE_IO_ERROR; }
    swprintf(sidecar,required+64,L"%ls.so5-trophy.lock",path);
    /* Serialize cooperating threads/processes without a gameplay-blocking retry.
     * A busy external writer is reported; the original document is left intact. */
    HANDLE lock=CreateFileW(sidecar,GENERIC_READ|GENERIC_WRITE|DELETE,0,NULL,OPEN_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
    if (lock==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError(); free(sidecar); free(path);
        return error==ERROR_SHARING_VIOLATION?TROPHY_FILE_BUSY:TROPHY_FILE_IO_ERROR;
    }
    char saved[128][21],body[16385];
    enum TrophyFileResult result=trophy_file_read(path,saved);
    int changed=0, first=1, complete=0;
    HANDLE output=INVALID_HANDLE_VALUE;
    DWORD written=0;
    size_t used=13;
    static volatile LONG sequence;
    if (result>=TROPHY_FILE_BUSY) goto done;
    for (unsigned id=0;id<128;++id) {
        if (remove && remove[id] && saved[id][0]) { memset(saved[id],0,sizeof(saved[id])); changed=1; }
        else if (incoming[id][0] && !saved[id][0]) { memcpy(saved[id],incoming[id],sizeof(saved[id])); changed=1; }
    }
    if (!changed) { result=TROPHY_FILE_UNCHANGED; goto done; }
    result=TROPHY_FILE_IO_ERROR;
    memcpy(body,"{\"unlocked\":{",used);
    for (unsigned number=0;number<128;++number) if (saved[number][0]) {
        int n=snprintf(body+used,sizeof(body)-used,"%s\"%03u\":\"%s\"",first?"":",",number,saved[number]);
        if (n<0 || (size_t)n>=sizeof(body)-used) goto done;
        used+=(size_t)n; first=0;
    }
    memcpy(body+used,"}}\n",3); used+=3;
    swprintf(sidecar,required+64,L"%ls.so5-%lu-%lu.tmp",path,
             (unsigned long)GetCurrentProcessId(),(unsigned long)InterlockedIncrement(&sequence));
    output=CreateFileW(sidecar,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (output==INVALID_HANDLE_VALUE) goto done;
    complete=WriteFile(output,body,(DWORD)used,&written,NULL) && written==used && FlushFileBuffers(output);
    if (!CloseHandle(output)) complete=0;
    if (complete && MoveFileExW(sidecar,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) result=TROPHY_FILE_SAVED;
    else DeleteFileW(sidecar); /* Only our successfully created temporary file. */
done:
    CloseHandle(lock); free(sidecar); free(path); return result;
}
static inline enum TrophyFileResult trophy_file_merge(const wchar_t *path, char incoming[128][21]) {
    return trophy_file_update(path,incoming,NULL);
}
static inline enum TrophyFileResult trophy_file_remove(const wchar_t *path,const unsigned char remove[128]) {
    char empty[128][21]={{0}};
    return trophy_file_update(path,empty,remove);
}
static inline enum TrophyFileResult trophy_file_read_env(const wchar_t *key,char saved[128][21]) {
    memset(saved,0,128*21);
    DWORD length=GetEnvironmentVariableW(key,NULL,0);
    if (!length) return TROPHY_FILE_SKIPPED;
    if (length>32700) return TROPHY_FILE_IO_ERROR;
    wchar_t *path=(wchar_t*)calloc(length,sizeof(wchar_t));
    if (!path) return TROPHY_FILE_IO_ERROR;
    DWORD got=GetEnvironmentVariableW(key,path,length);
    enum TrophyFileResult result=got && got<length?trophy_file_read(path,saved):TROPHY_FILE_IO_ERROR;
    free(path); return result;
}
/* Local presentation IDs are bounded and strictly parsed. Invalid input is ignored in full. */
static inline int trophy_manual_ids(const wchar_t *ids,unsigned char flags[128]) {
    unsigned char parsed[128]={0};
    memset(flags,0,128);
    if (!ids || !*ids) return 1;
    for (;;) {
        unsigned id=0, digits=0;
        while (*ids>=L'0' && *ids<=L'9') { if(++digits>2)return 0; id=id*10+(unsigned)(*ids++-L'0'); }
        if(!digits || id<1 || id>40 || parsed[id])return 0;
        parsed[id]=1;
        if(!*ids)break;
        if(*ids++!=L',' || !*ids)return 0;
    }
    memcpy(flags,parsed,128);return 1;
}
/* Only actual local gameplay or separately authorized grant state contributes to Platinum.
 * Manual display choices do not contribute. The earliest persisted timestamps are preserved. */
static inline int trophy_local_state(char genuine[128][21],char granted[128][21],char effective[128][21]) {
    memset(effective,0,128*21);
    int complete=1;
    for (unsigned i=1;i<=40;++i) {
        if(genuine[i][0])memcpy(effective[i],genuine[i],21);
        else if(granted[i][0])memcpy(effective[i],granted[i],21);
        else complete=0;
    }
    if(complete) {
        if(genuine[0][0])memcpy(effective[0],genuine[0],21);
        else if(granted[0][0])memcpy(effective[0],granted[0],21);
        else for(unsigned i=1;i<=40;++i)if(strcmp(effective[i],effective[0])>0)memcpy(effective[0],effective[i],21);
    }
    return complete;
}
/* Imported local backups may affect view/guest non-Platinum flags, not the
 * authentic evidence used by trophy_local_state. Never overwrite genuine dates. */
static inline void trophy_portable_overlay(char effective[128][21], const char portable[128][21]) {
    for (unsigned id=1; id<=40; ++id)
        if(!effective[id][0] && portable[id][0])memcpy(effective[id],portable[id],21);
}
static inline enum TrophyFileResult trophy_file_note_env(int32_t id, const wchar_t *key) {
    if (id<0 || id>127) return TROPHY_FILE_SKIPPED;
    DWORD length=GetEnvironmentVariableW(key,NULL,0);
    if (!length) return TROPHY_FILE_SKIPPED;
    if (length>32700) return TROPHY_FILE_IO_ERROR;
    wchar_t *path=(wchar_t*)calloc(length,sizeof(wchar_t));
    if (!path) return TROPHY_FILE_IO_ERROR;
    DWORD got=GetEnvironmentVariableW(key,path,length);
    enum TrophyFileResult result=TROPHY_FILE_IO_ERROR;
    if (got && got<length) {
        char incoming[128][21]={{0}};
        SYSTEMTIME utc;
        GetSystemTime(&utc);
        const int formatted=snprintf(incoming[id],sizeof(incoming[id]),"%04u-%02u-%02uT%02u:%02u:%02uZ",
            (unsigned)utc.wYear,(unsigned)utc.wMonth,(unsigned)utc.wDay,
            (unsigned)utc.wHour,(unsigned)utc.wMinute,(unsigned)utc.wSecond);
        if (formatted==20) result=trophy_file_merge(path,incoming);
    }
    free(path);
    return result;
}
static inline enum TrophyFileResult trophy_file_note(int32_t id) {
    return trophy_file_note_env(id,L"PS4RT_TROPHY_FILE");
}

/* Unified SO5 journal: only DPAPI-authenticated entries called through the
 * native game service are labelled natural. Legacy plaintext is preserved as
 * unverified progress. Local DPAPI protects at rest against corruption and
 * other accounts; it is not PSN proof or a defence against the account owner. */
typedef struct TrophyJournal {
    char natural[128][21], authorized[128][21], legacy[128][21];
    unsigned char legacy_grants_migrated;
} TrophyJournal;
#define SO5_TROPHY_JOURNAL_MAX 32768
static inline int trophy_journal_rows_valid(const char rows[128][21]) {
    for(unsigned id=0;id<128;++id) {
        if(rows[id][0]) {
            if(rows[id][20] || !trophy_timestamp_valid(rows[id]))return 0;
        }else for(unsigned n=1;n<21;++n)if(rows[id][n])return 0;
    }
    return 1;
}
static inline int trophy_journal_valid(const TrophyJournal *journal) {
    return journal->legacy_grants_migrated<=1 && !journal->natural[0][0] && !journal->authorized[0][0] &&
        trophy_journal_rows_valid(journal->natural) && trophy_journal_rows_valid(journal->authorized) &&
        trophy_journal_rows_valid(journal->legacy);
}
static inline enum TrophyFileResult trophy_journal_raw(const wchar_t *path,unsigned char *bytes,DWORD capacity,DWORD *size) {
    *size=0;
    if(!path||!*path)return TROPHY_FILE_SKIPPED;
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(h==INVALID_HANDLE_VALUE){const DWORD error=GetLastError();return (error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND)?TROPHY_FILE_SKIPPED:
        error==ERROR_SHARING_VIOLATION?TROPHY_FILE_BUSY:TROPHY_FILE_IO_ERROR;}
    BY_HANDLE_FILE_INFORMATION info; LARGE_INTEGER length;
    int bounded=GetFileType(h)==FILE_TYPE_DISK && GetFileInformationByHandle(h,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        GetFileSizeEx(h,&length) && length.QuadPart>0&&length.QuadPart<=capacity;
    DWORD got=0;int complete=bounded&&ReadFile(h,bytes,(DWORD)length.QuadPart,&got,NULL)&&got==length.QuadPart;
    CloseHandle(h);if(!bounded)return TROPHY_FILE_INVALID;if(!complete)return TROPHY_FILE_IO_ERROR;
    *size=got;return TROPHY_FILE_UNCHANGED;
}
/* A non-progress marker remembers that this path has been migrated. It is
 * not a security boundary against an owner who deletes both journal and marker. */
static inline int trophy_journal_marker(const wchar_t *path,int create) {
    if(!path||!*path)return 0;
    size_t n=wcslen(path)+16;
    wchar_t *marker=(wchar_t*)calloc(n,sizeof(wchar_t));if(!marker)return 0;
    swprintf(marker,n,L"%ls.protected",path);
    DWORD attrs=GetFileAttributesW(marker);
    int present=attrs!=INVALID_FILE_ATTRIBUTES;
    if(create&&!present) {
        HANDLE h=CreateFileW(marker,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_NEW,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_WRITE_THROUGH,NULL);
        if(h!=INVALID_HANDLE_VALUE){const char text[]="SO5 protected journal (no progress data)\n";DWORD wrote=0;
            present=WriteFile(h,text,sizeof(text)-1,&wrote,NULL)&&wrote==sizeof(text)-1&&FlushFileBuffers(h);
            CloseHandle(h);if(!present)DeleteFileW(marker);
        }else present=GetFileAttributesW(marker)!=INVALID_FILE_ATTRIBUTES;
    }
    free(marker);return present;
}
static inline enum TrophyFileResult trophy_journal_read(const wchar_t *path,TrophyJournal *journal,int *protected_format) {
    static const char prefix[]="{\"format\":\"so5-unlocked-protected\",\"version\":1,\"data\":\"";
    static const char suffix[]="\"}\n";
    static const unsigned char marker[]="SO5JNL01";
    unsigned char bytes[SO5_TROPHY_JOURNAL_MAX];DWORD size=0;
    memset(journal,0,sizeof(*journal));if(protected_format)*protected_format=0;
    enum TrophyFileResult status=trophy_journal_raw(path,bytes,sizeof(bytes),&size);
    if(status!=TROPHY_FILE_UNCHANGED)return status;
    const size_t p=sizeof(prefix)-1,s=sizeof(suffix)-1;
    if(size>p+s&&!memcmp(bytes,prefix,p)&&!memcmp(bytes+size-s,suffix,s)) {
        const DWORD encoded=size-(DWORD)(p+s);
        unsigned char ciphertext[SO5_TROPHY_JOURNAL_MAX];DWORD n=sizeof(ciphertext);
        for(DWORD i=0;i<encoded;++i) {
            unsigned char c=bytes[p+i];
            if(!(c>='A'&&c<='Z')&&!(c>='a'&&c<='z')&&!(c>='0'&&c<='9')&&c!='+'&&c!='/'&&c!='=')return TROPHY_FILE_INVALID;
        }
        if(!CryptStringToBinaryA((const char*)bytes+p,encoded,CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,ciphertext,&n,NULL,NULL)||!n)return TROPHY_FILE_INVALID;
        DATA_BLOB input={n,ciphertext},plain={0};
        if(!CryptUnprotectData(&input,NULL,NULL,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&plain))return TROPHY_FILE_INVALID;
        const int matched=plain.cbData==sizeof(marker)-1+sizeof(*journal)&&!memcmp(plain.pbData,marker,sizeof(marker)-1);
        if(matched)memcpy(journal,plain.pbData+sizeof(marker)-1,sizeof(*journal));
        SecureZeroMemory(plain.pbData,plain.cbData);LocalFree(plain.pbData);
        if(!matched||!trophy_journal_valid(journal)){memset(journal,0,sizeof(*journal));return TROPHY_FILE_INVALID;}
        if(protected_format)*protected_format=1;
        return TROPHY_FILE_UNCHANGED;
    }
    /* Legacy raw JSON has no authenticated provenance, even if its timestamps
       are plausible; preserve all entries, never certify them as natural. */
    if(trophy_journal_marker(path,0)||size>16384||!trophy_file_parse((const char*)bytes,size,journal->legacy)){
        memset(journal,0,sizeof(*journal));return TROPHY_FILE_INVALID;
    }
    return TROPHY_FILE_UNCHANGED;
}
static inline int trophy_journal_backup(const wchar_t *source,const wchar_t *backup) {
    unsigned char first[SO5_TROPHY_JOURNAL_MAX],second[SO5_TROPHY_JOURNAL_MAX];DWORD n=0,m=0;
    if(trophy_journal_raw(source,first,sizeof(first),&n)!=TROPHY_FILE_UNCHANGED)return 0;
    if(!CopyFileW(source,backup,TRUE)) {
        const DWORD error=GetLastError();if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS)return 0;
    }
    return trophy_journal_raw(backup,second,sizeof(second),&m)==TROPHY_FILE_UNCHANGED&&m==n&&!memcmp(first,second,n);
}
static inline int trophy_journal_archive(const wchar_t *source,const wchar_t *backup) {
    if(GetFileAttributesW(source)==INVALID_FILE_ATTRIBUTES) {
        DWORD e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;
    }
    /* Never overwrite a historical backup or discard different bytes. */
    return trophy_journal_backup(source,backup)&&DeleteFileW(source);
}
/* Pending delivery contains no qualifying evidence, but an interrupted
 * filename migration must preserve each notification and original bytes. */
static inline int trophy_pending_migrate(const wchar_t *source,const wchar_t *destination,const wchar_t *backup) {
    char pending[128][21]={0},verified[128][21]={0};
    const enum TrophyFileResult read=trophy_file_read(source,pending);
    if(read==TROPHY_FILE_SKIPPED)return 1;
    if(read>=TROPHY_FILE_BUSY||trophy_file_merge(destination,pending)>=TROPHY_FILE_BUSY||
       trophy_file_read(destination,verified)>=TROPHY_FILE_BUSY)return 0;
    for(int id=0;id<128;++id)if(pending[id][0]&&!verified[id][0])return 0;
    return trophy_journal_archive(source,backup);
}
static inline enum TrophyFileResult trophy_journal_publish(const wchar_t *path,const TrophyJournal *journal) {
    const char prefix[]="{\"format\":\"so5-unlocked-protected\",\"version\":1,\"data\":\"";
    const char suffix[]="\"}\n";
    const unsigned char marker[]="SO5JNL01";
    unsigned char body[sizeof(marker)-1+sizeof(TrophyJournal)];
    if(!trophy_journal_valid(journal))return TROPHY_FILE_INVALID;
    memcpy(body,marker,sizeof(marker)-1);memcpy(body+sizeof(marker)-1,journal,sizeof(*journal));
    DATA_BLOB input={(DWORD)sizeof(body),body},encrypted={0};
    const int sealed=CryptProtectData(&input,L"SO5 local achievement journal v1",NULL,NULL,NULL,
        CRYPTPROTECT_UI_FORBIDDEN,&encrypted);
    SecureZeroMemory(body,sizeof(body));if(!sealed)return TROPHY_FILE_IO_ERROR;
    char encoded[SO5_TROPHY_JOURNAL_MAX];DWORD encoded_size=sizeof(encoded);
    const int converted=CryptBinaryToStringA(encrypted.pbData,encrypted.cbData,CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,encoded,&encoded_size);
    LocalFree(encrypted.pbData);
    if(!converted || !encoded_size)return TROPHY_FILE_IO_ERROR;
    size_t content_length=strlen(encoded);
    if(sizeof(prefix)-1+content_length+sizeof(suffix)-1>SO5_TROPHY_JOURNAL_MAX)return TROPHY_FILE_IO_ERROR;
    const size_t capacity=wcslen(path)+96;
    wchar_t *temp=(wchar_t*)calloc(capacity,sizeof(wchar_t));if(!temp)return TROPHY_FILE_IO_ERROR;
    static volatile LONG sequence;
    swprintf(temp,capacity,L"%ls.so5-journal-%lu-%lu.tmp",path,(unsigned long)GetCurrentProcessId(),
        (unsigned long)InterlockedIncrement(&sequence));
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,NULL);
    enum TrophyFileResult result=TROPHY_FILE_IO_ERROR;
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD n=0;
        int ok=WriteFile(file,prefix,sizeof(prefix)-1,&n,NULL)&&n==sizeof(prefix)-1&&
            WriteFile(file,encoded,(DWORD)content_length,&n,NULL)&&n==content_length&&
            WriteFile(file,suffix,sizeof(suffix)-1,&n,NULL)&&n==sizeof(suffix)-1&&FlushFileBuffers(file);
        if(!CloseHandle(file))ok=0;
        TrophyJournal check;int protected_format=0;
        if(ok&&trophy_journal_read(temp,&check,&protected_format)==TROPHY_FILE_UNCHANGED&&protected_format&&
           !memcmp(journal,&check,sizeof(check))&&MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            result=TROPHY_FILE_SAVED;
        else DeleteFileW(temp);
    }
    free(temp);return result;
}
static inline enum TrophyFileResult trophy_journal_update(const wchar_t *input_path,
    const char natural[128][21],const char authorized[128][21],const char legacy_additions[128][21],
    const unsigned char removal[128],int migrate_grants) {
    if(!input_path||!*input_path)return TROPHY_FILE_SKIPPED;
    if((natural&&!trophy_journal_rows_valid(natural))||(authorized&&!trophy_journal_rows_valid(authorized))||
       (legacy_additions&&!trophy_journal_rows_valid(legacy_additions)))return TROPHY_FILE_INVALID;
    DWORD required=GetFullPathNameW(input_path,0,NULL,NULL);
    if(!required||required>32700)return TROPHY_FILE_IO_ERROR;
    wchar_t *path=(wchar_t*)calloc(required,sizeof(wchar_t)),*sidecar=(wchar_t*)calloc(required+96,sizeof(wchar_t));
    if(!path||!sidecar){free(path);free(sidecar);return TROPHY_FILE_IO_ERROR;}
    DWORD got=GetFullPathNameW(input_path,required,path,NULL);
    if(!got||got>=required){free(path);free(sidecar);return TROPHY_FILE_IO_ERROR;}
    swprintf(sidecar,required+96,L"%ls.so5-trophy.lock",path);
    HANDLE lock=CreateFileW(sidecar,GENERIC_READ|GENERIC_WRITE|DELETE,0,NULL,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
    if(lock==INVALID_HANDLE_VALUE){DWORD e=GetLastError();free(path);free(sidecar);return e==ERROR_SHARING_VIOLATION?TROPHY_FILE_BUSY:TROPHY_FILE_IO_ERROR;}
    TrophyJournal before,after;int secured=0;enum TrophyFileResult result=trophy_journal_read(path,&before,&secured);
    if(result>=TROPHY_FILE_BUSY)goto journal_done;
    after=before;
    if(authorized)memcpy(after.authorized,authorized,sizeof(after.authorized));
    for(unsigned id=0;id<128;++id) {
        if(removal&&removal[id]) {
            memset(after.natural[id],0,21);memset(after.authorized[id],0,21);memset(after.legacy[id],0,21);
        }else {
            if(natural&&natural[id][0]&&!after.natural[id][0])memcpy(after.natural[id],natural[id],21);
            if(legacy_additions&&!before.legacy_grants_migrated&&legacy_additions[id][0]&&!after.legacy[id][0]&&
               !after.natural[id][0]&&!after.authorized[id][0])memcpy(after.legacy[id],legacy_additions[id],21);
        }
    }
    if(migrate_grants)after.legacy_grants_migrated=1;
    if(!memcmp(&before,&after,sizeof(before))&&(secured||result==TROPHY_FILE_SKIPPED)){
        result=secured&&!trophy_journal_marker(path,1)?TROPHY_FILE_IO_ERROR:TROPHY_FILE_UNCHANGED;goto journal_done;}
    if(!secured&&result==TROPHY_FILE_UNCHANGED) {
        swprintf(sidecar,required+96,L"%ls.legacy.bak",path);
        if(!trophy_journal_backup(path,sidecar)){result=TROPHY_FILE_IO_ERROR;goto journal_done;}
    }
    result=trophy_journal_publish(path,&after);
    if(result==TROPHY_FILE_SAVED&&!trophy_journal_marker(path,1))result=TROPHY_FILE_IO_ERROR;
journal_done:
    CloseHandle(lock);free(path);free(sidecar);return result;
}
static inline enum TrophyFileResult trophy_journal_read_env(const wchar_t *key,TrophyJournal *journal) {
    memset(journal,0,sizeof(*journal));DWORD length=GetEnvironmentVariableW(key,NULL,0);
    if(!length)return TROPHY_FILE_SKIPPED;if(length>32700)return TROPHY_FILE_IO_ERROR;
    wchar_t *path=(wchar_t*)calloc(length,sizeof(wchar_t));if(!path)return TROPHY_FILE_IO_ERROR;
    DWORD got=GetEnvironmentVariableW(key,path,length);
    enum TrophyFileResult result=got&&got<length?trophy_journal_read(path,journal,NULL):TROPHY_FILE_IO_ERROR;
    free(path);return result;
}
static inline int trophy_journal_qualified(const TrophyJournal *journal,char effective[128][21],int show_legacy_platinum) {
    /* Cast away const only because the established helper accepts arrays that
       it does not modify. This is host-local evidence, never PSN validation. */
    int complete=trophy_local_state((char (*)[21])journal->natural,(char (*)[21])journal->authorized,effective);
    for(unsigned id=1;id<=40;++id)if(!effective[id][0]&&journal->legacy[id][0])memcpy(effective[id],journal->legacy[id],21);
    if(show_legacy_platinum&&!effective[0][0]&&journal->legacy[0][0])memcpy(effective[0],journal->legacy[0],21);
    return complete;
}
static inline int trophy_journal_all_natural(const TrophyJournal *journal) {
    for(unsigned id=1;id<=40;++id)if(!journal->natural[id][0])return 0;
    return 1;
}
static inline enum TrophyFileResult trophy_journal_note_env(int32_t id,const wchar_t *key) {
    if(id<=0||id>40)return TROPHY_FILE_SKIPPED; // derive Platinum; never label a generated one natural
    DWORD length=GetEnvironmentVariableW(key,NULL,0);
    if(!length)return TROPHY_FILE_SKIPPED;if(length>32700)return TROPHY_FILE_IO_ERROR;
    wchar_t *path=(wchar_t*)calloc(length,sizeof(wchar_t));if(!path)return TROPHY_FILE_IO_ERROR;
    DWORD got=GetEnvironmentVariableW(key,path,length);enum TrophyFileResult result=TROPHY_FILE_IO_ERROR;
    if(got&&got<length) {
        char incoming[128][21]={{0}};SYSTEMTIME utc;GetSystemTime(&utc);
        int n=snprintf(incoming[id],21,"%04u-%02u-%02uT%02u:%02u:%02uZ",(unsigned)utc.wYear,(unsigned)utc.wMonth,
            (unsigned)utc.wDay,(unsigned)utc.wHour,(unsigned)utc.wMinute,(unsigned)utc.wSecond);
        if(n==20)result=trophy_journal_update(path,incoming,NULL,NULL,NULL,0);
    }
    free(path);return result;
}
#endif

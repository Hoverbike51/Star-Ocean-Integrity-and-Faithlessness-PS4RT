// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Portable player presentation state. Import data is a self-reported local
// backup, not authenticated achievements or owner grants on this machine.
// Never write it to unlocked.json/granted.json, or feed it to Platinum proof.
#include "achievement_manual.h"

namespace So5AchievementPortable {
namespace fs=std::filesystem;
namespace Manual=So5AchievementManual;
using Catalog=So5Achievements::Catalog;
using Overrides=Manual::Overrides;
inline constexpr size_t Limit=So5Achievements::Limit;
using Dates=std::array<std::array<char,21>,Limit>;
inline constexpr wchar_t ImportName[]=L"portable-imports.json";
inline constexpr wchar_t EffectiveName[]=L"portable-effective.json";
inline constexpr size_t MaxBytes=256*1024;
struct Imported {
    Dates game{},grants{},legacy{};
    Overrides manual{};
    bool operator==(const Imported&) const=default;
};
struct Pack {
    Dates game{},grants{},legacy{};
    Overrides manual{};
    Imported imported{};
};
enum class Result { Missing, Loaded, Unchanged, Saved, SavedNeedsSync, Invalid,
                    Conflict, Guarded, Busy, Exists, IoError };
enum class Provenance { None, ImportedGame, ImportedGrant, ImportedManual, ImportedLegacy };
inline fs::path ImportedPath(const fs::path& directory) {
    return directory.empty()?fs::path{}:directory/ImportName;
}
inline fs::path EffectivePath(const fs::path& directory) {
    return directory.empty()?fs::path{}:directory/EffectiveName;
}
inline bool ValidGameId(std::wstring_view id) {
    return id==L"CUSA03219" || id==L"CUSA03246" || id==L"CUSA01722" || id==L"CUSA03567";
}
inline bool ValidTitleDirectory(const fs::path& directory,std::wstring_view id) {
    return !directory.empty()&&ValidGameId(id)&&directory.filename().wstring()==id;
}
inline bool ValidGameCatalog(const Catalog& c) {
    if(!Manual::ValidCanonical(c))return false;
    unsigned b=0,s=0,g=0;
    for(size_t id=0;id<c.size();++id) {
        if(bool(c[id])!=(id<=40))return false;
        if(!c[id])continue;
        if(id==0) {if(c[id]->grade!='P')return false;}
        else if(c[id]->grade=='B')++b;
        else if(c[id]->grade=='S')++s;
        else if(c[id]->grade=='G')++g;
        else return false;
    }
    return b==22&&s==16&&g==2;
}
inline bool ValidDates(const Catalog& c,const Dates& rows) {
    for(size_t id=0;id<rows.size();++id) {
        const auto& stamp=rows[id];
        if(stamp[0]) {
            if(!c[id]||!Manual::ValidTimestamp(stamp.data()))return false;
        }else if(std::any_of(stamp.begin(),stamp.end(),[](char x){return x!=0;}))return false;
    }
    return true;
}
inline bool ValidImported(const Catalog& c,const Imported& rows) {
    return ValidDates(c,rows.game)&&ValidDates(c,rows.grants)&&ValidDates(c,rows.legacy)&&
        Manual::Validate(c,rows.manual)==Manual::Result::Loaded;
}
inline bool EffectiveManual(const Catalog& c,const Imported& imported,const Overrides& local,Overrides& out) {
    if(Manual::Validate(c,local)!=Manual::Result::Loaded||!ValidImported(c,imported))return false;
    auto effective=imported.manual;
    for(size_t id=0;id<Limit;++id)if(local[id].mode!=Manual::Mode::Automatic)effective[id]=local[id];
    if(Manual::Validate(c,effective)!=Manual::Result::Loaded)return false;
    out=effective;return true;
}
inline bool ValidPack(const Catalog& c,const Pack& p) {
    return ValidDates(c,p.game)&&ValidDates(c,p.grants)&&ValidDates(c,p.legacy)&&ValidImported(c,p.imported)&&
        Manual::Validate(c,p.manual)==Manual::Result::Loaded;
}

// Strict bounded JSON; IDs, not translated names, determine trophy identity.
// Local buckets are not portable authorization. On import they are moved only
// into the explicitly unverified imported buckets, never authentic journals.
template<class Callback>
inline bool ReadMap(TrophyJson& j,const Catalog& catalog,Callback&& callback) {
    if(!trophy_json_take(&j,'{'))return false;
    std::array<bool,Limit> seen{};
    trophy_json_space(&j);
    if(j.at<j.end&&*j.at!='}')for(;;) {
        std::string key,value;
        if(!Manual::ReadString(j,key,3)||key.size()!=3||
           !std::all_of(key.begin(),key.end(),[](char c){return c>='0'&&c<='9';})||
           !trophy_json_take(&j,':')||!Manual::ReadString(j,value,20))return false;
        const size_t id=unsigned(key[0]-'0')*100+unsigned(key[1]-'0')*10+unsigned(key[2]-'0');
        if(id>=Limit||seen[id]||!catalog[id]||!callback(id,value))return false;
        seen[id]=true;
        trophy_json_space(&j);
        if(j.at==j.end)return false;
        if(*j.at=='}')break;
        if(!trophy_json_take(&j,','))return false;
    }
    return trophy_json_take(&j,'}')!=0;
}
inline bool ReadDates(TrophyJson& j,const Catalog& c,Dates& rows) {
    return ReadMap(j,c,[&](size_t id,const std::string& value) {
        if(value.size()!=20||!Manual::ValidTimestamp(value.c_str()))return false;
        std::memcpy(rows[id].data(),value.c_str(),21);return true;
    });
}
inline bool ReadManual(TrophyJson& j,const Catalog& c,Overrides& rows) {
    return ReadMap(j,c,[&](size_t id,const std::string& value) {
        if(value=="locked")rows[id].mode=Manual::Mode::Locked;
        else if(value.size()==20&&Manual::ValidTimestamp(value.c_str())) {
            rows[id].mode=Manual::Mode::Unlocked;
            std::memcpy(rows[id].timestamp.data(),value.c_str(),21);
        }else return false;
        return true;
    });
}
inline bool Parse(std::string_view text,std::wstring_view gameId,const Catalog& c,bool localStore,Pack& out) {
    if(text.empty()||text.size()>MaxBytes||!ValidGameId(gameId)||!ValidGameCatalog(c))return false;
    const auto game=std::string(gameId.begin(),gameId.end());
    TrophyJson j{text.data(),text.data()+text.size()};
    Pack parsed{};
    unsigned seen=0;
    if(!trophy_json_take(&j,'{'))return false;
    for(;;) {
        std::string field,value;
        if(!Manual::ReadString(j,field,32)||!trophy_json_take(&j,':'))return false;
        if(field=="format"&&!(seen&1)) {
            if(!Manual::ReadString(j,value,32)||value!=(localStore?"so5-achievements-imported":"so5-achievements-portable"))return false;
            seen|=1;
        }else if(field=="version"&&!(seen&2)) {
            unsigned version;
            if(!Manual::ReadUnsigned(j,version,1)||version!=1)return false;
            seen|=2;
        }else if(field=="gameId"&&!(seen&4)) {
            if(!Manual::ReadString(j,value,9)||value!=game)return false;
            seen|=4;
        }else if(!localStore&&field=="earnedLocal"&&!(seen&8)) {
            if(!ReadDates(j,c,parsed.game))return false;
            seen|=8;
        }else if(!localStore&&field=="grantedLocal"&&!(seen&16)) {
            if(!ReadDates(j,c,parsed.grants))return false;
            seen|=16;
        }else if(!localStore&&field=="manual"&&!(seen&32)) {
            if(!ReadManual(j,c,parsed.manual))return false;
            seen|=32;
        }else if(field=="importedGame"&&!(seen&64)) {
            if(!ReadDates(j,c,parsed.imported.game))return false;
            seen|=64;
        }else if(field=="importedGrant"&&!(seen&128)) {
            if(!ReadDates(j,c,parsed.imported.grants))return false;
            seen|=128;
        }else if(field=="importedManual"&&!(seen&256)) {
            if(!ReadManual(j,c,parsed.imported.manual))return false;
            seen|=256;
        }else if(!localStore&&field=="legacyLocal"&&!(seen&512)) {
            if(!ReadDates(j,c,parsed.legacy))return false;
            seen|=512;
        }else if(field=="importedLegacy"&&!(seen&1024)) {
            if(!ReadDates(j,c,parsed.imported.legacy))return false;
            seen|=1024;
        }else return false;
        trophy_json_space(&j);
        if(j.at==j.end)return false;
        if(*j.at=='}'){++j.at;break;}
        if(!trophy_json_take(&j,','))return false;
    }
    trophy_json_space(&j);
    if(j.at!=j.end||(seen&511u)!=(localStore?455u:511u)||!ValidPack(c,parsed))return false;
    out=std::move(parsed);return true;
}
inline void AppendId(std::string& text,size_t id) {
    text+='"';text+=char('0'+id/100);text+=char('0'+id/10%10);text+=char('0'+id%10);text+="\": ";
}
inline void AppendDates(std::string& text,const Dates& rows) {
    text+='{';bool first=true;
    for(size_t id=0;id<Limit;++id)if(rows[id][0]) {
        text+=first?"\n    ":",\n    ";first=false;
        AppendId(text,id);
        Manual::AppendJsonString(text,std::string_view(rows[id].data(),20));
    }
    if(!first)text+="\n  ";
    text+='}';
}
inline void AppendManual(std::string& text,const Overrides& rows) {
    text+='{';bool first=true;
    for(size_t id=0;id<Limit;++id)if(rows[id].mode!=Manual::Mode::Automatic) {
        text+=first?"\n    ":",\n    ";first=false;
        AppendId(text,id);
        Manual::AppendJsonString(text,rows[id].mode==Manual::Mode::Locked?std::string_view("locked"):
            std::string_view(rows[id].timestamp.data(),20));
    }
    if(!first)text+="\n  ";
    text+='}';
}
inline std::string Serialize(std::wstring_view gameId,const Catalog& c,bool localStore,const Pack& p) {
    if(!ValidGameId(gameId)||!ValidGameCatalog(c)||!ValidPack(c,p))return {};
    if(localStore&&(p.game!=Dates{}||p.grants!=Dates{}||p.legacy!=Dates{}||p.manual!=Overrides{}))return {};
    std::string text="{\n  \"format\": ";
    Manual::AppendJsonString(text,localStore?"so5-achievements-imported":"so5-achievements-portable");
    text+=",\n  \"version\": 1,\n  \"gameId\": ";
    Manual::AppendJsonString(text,std::string(gameId.begin(),gameId.end()));
    if(!localStore) {
        text+=",\n  \"earnedLocal\": ";AppendDates(text,p.game);
        text+=",\n  \"grantedLocal\": ";AppendDates(text,p.grants);
        text+=",\n  \"manual\": ";AppendManual(text,p.manual);
        if(p.legacy!=Dates{}){text+=",\n  \"legacyLocal\": ";AppendDates(text,p.legacy);}
    }
    text+=",\n  \"importedGame\": ";AppendDates(text,p.imported.game);
    text+=",\n  \"importedGrant\": ";AppendDates(text,p.imported.grants);
    text+=",\n  \"importedManual\": ";AppendManual(text,p.imported.manual);
    if(p.imported.legacy!=Dates{}){text+=",\n  \"importedLegacy\": ";AppendDates(text,p.imported.legacy);}
    text+="\n}\n";
    return text.size()<=MaxBytes?text:std::string{};
}
inline Result ReadBytes(const fs::path& path,std::string& out) {
    if(path.empty())return Result::Invalid;
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
        OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) {
        const auto error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND)return Result::Missing;
        return error==ERROR_SHARING_VIOLATION?Result::Busy:Result::IoError;
    }
    LARGE_INTEGER size{};DWORD got=0;
    const bool stated=GetFileSizeEx(h,&size)!=FALSE;
    const bool bounded=stated&&size.QuadPart>0&&size.QuadPart<=LONGLONG(MaxBytes);
    std::string text;
    if(bounded)try{text.resize(size_t(size.QuadPart));}catch(const std::exception&){CloseHandle(h);return Result::IoError;}
    const bool complete=bounded&&ReadFile(h,text.data(),DWORD(text.size()),&got,nullptr)&&got==text.size();
    CloseHandle(h);
    if(!stated||(bounded&&!complete))return Result::IoError;
    if(!complete)return Result::Invalid;
    out=std::move(text);return Result::Loaded;
}
inline Result ReadImported(const fs::path& directory,std::wstring_view gameId,const Catalog& c,Imported& out) {
    if(!ValidTitleDirectory(directory,gameId)||!ValidGameCatalog(c))return Result::Invalid;
    std::string text;
    const auto status=ReadBytes(ImportedPath(directory),text);
    if(status==Result::Missing){out={};return status;}
    if(status!=Result::Loaded)return status;
    Pack parsed{};
    if(!Parse(text,gameId,c,true,parsed))return Result::Invalid;
    out=std::move(parsed.imported);return Result::Loaded;
}
inline bool EqualInsensitive(std::wstring_view a,std::wstring_view b) {
    return CompareStringOrdinal(a.data(),int(a.size()),b.data(),int(b.size()),TRUE)==CSTR_EQUAL;
}
inline bool ExportPathAllowed(const fs::path& path) {
    if(path.empty()||!EqualInsensitive(path.extension().wstring(),L".json"))return false;
    const auto filename=path.filename().wstring();
    for(const wchar_t* reserved:{L"unlocked.json",L"catalogue.json",L"catalog.json",L"granted.json",L"pending-grants.json",L"pending-trophy.json",ImportName,EffectiveName})
        if(EqualInsensitive(filename,reserved))return false;
    return true;
}
// Publish through a new file in the same folder and a write-through rename.
// The export variant NEVER overwrites an existing file, even after a race.
inline Result AtomicPublish(const fs::path& path,std::string_view text,bool replace) {
    if(path.empty()||text.empty()||text.size()>MaxBytes)return Result::Invalid;
    static std::atomic_uint sequence{};
    const fs::path tmp=path.wstring()+L".portable-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(++sequence)+L".tmp";
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return Result::IoError;
    DWORD wrote=0;
    bool complete=WriteFile(h,text.data(),DWORD(text.size()),&wrote,nullptr)&&wrote==text.size()&&FlushFileBuffers(h);
    if(!CloseHandle(h))complete=false;
    const auto flags=MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0);
    if(complete&&MoveFileExW(tmp.c_str(),path.c_str(),flags))return Result::Saved;
    const auto error=GetLastError();
    DeleteFileW(tmp.c_str()); // only a temporary file created by this invocation
    return !replace&&(error==ERROR_ALREADY_EXISTS||error==ERROR_FILE_EXISTS)?Result::Exists:Result::IoError;
}
inline Result Export(const fs::path& path,std::wstring_view gameId,const Catalog& c,
                     const char (&genuine)[Limit][21],const char (&granted)[Limit][21],
                     const Overrides& local,const Imported& imported,const char (*legacy)[21]=nullptr) {
    if(!ExportPathAllowed(path))return Result::Invalid;
    Pack p{};
    for(size_t id=0;id<Limit;++id) {
        std::memcpy(p.game[id].data(),genuine[id],21);
        std::memcpy(p.grants[id].data(),granted[id],21);
        if(legacy&&c[id])std::memcpy(p.legacy[id].data(),legacy[id],21);
    }
    // Platinum derived locally from all 40 qualified rows is exported as an
    // explicit claim. Import still treats it as unverified, never a new award.
    char effective[Limit][21]{};
    if(trophy_local_state((char (*)[21])genuine,(char (*)[21])granted,effective)) {
        bool allNatural=true;
        for(int id=1;id<=40;++id)allNatural&=genuine[id][0]!=0;
        auto& platinum=allNatural?p.game[0]:p.grants[0];
        if(!platinum[0])std::memcpy(platinum.data(),effective[0],21);
    }
    p.manual=local;p.imported=imported;
    const auto text=Serialize(gameId,c,false,p);
    if(text.empty())return Result::Invalid;
    return AtomicPublish(path,text,false);
}
inline void Earliest(std::array<char,21>& into,const std::array<char,21>& from) {
    if(from[0]&&(!into[0]||std::memcmp(from.data(),into.data(),20)<0))into=from;
}
inline void MergeDates(Dates& into,const Dates& from) {
    for(size_t id=0;id<Limit;++id)Earliest(into[id],from[id]);
}
inline bool MergeManual(Overrides& into,const Overrides& from,bool preferSource) {
    for(size_t id=0;id<Limit;++id) {
        const auto& s=from[id];auto& d=into[id];
        if(s.mode==Manual::Mode::Automatic)continue;
        if(d.mode==Manual::Mode::Automatic)d=s;
        else if(d.mode==s.mode) {
            if(s.mode==Manual::Mode::Unlocked)Earliest(d.timestamp,s.timestamp);
        }else if(preferSource)d=s;
        else return false;
    }
    return true;
}
inline Imported Incoming(const Pack& p) {
    // All source-local claims lose their trust on a new installation.
    auto rows=p.imported;
    MergeDates(rows.game,p.game);MergeDates(rows.grants,p.grants);MergeDates(rows.legacy,p.legacy);
    MergeManual(rows.manual,p.manual,true); // source's current manual choice takes precedence
    return rows;
}
inline Result Merge(const Catalog& c,const Imported& before,const Imported& incoming,
                    const Overrides& local,Imported& after) {
    if(!ValidImported(c,before)||!ValidImported(c,incoming))return Result::Invalid;
    auto staged=before;
    MergeDates(staged.game,incoming.game);MergeDates(staged.grants,incoming.grants);MergeDates(staged.legacy,incoming.legacy);
    if(!MergeManual(staged.manual,incoming.manual,false))return Result::Conflict;
    Overrides effective{};
    if(!EffectiveManual(c,staged,local,effective))return Result::Guarded;
    after=staged;
    return staged==before?Result::Unchanged:Result::Saved;
}

// Presentation only: never replace an authentic effective timestamp. Explicitly
// claimed Platinum from an imported backup remains labeled imported (no auto-award).
// Conflicting combined local/manual quotas suppress imported manual unlocks only.
inline bool OverlayImported(const Catalog& c,const Imported& imported,const Overrides& local,
                            char (&display)[Limit][21],std::array<Provenance,Limit>* provenance=nullptr) {
    if(provenance)provenance->fill(Provenance::None);
    if(!ValidGameCatalog(c)||!ValidImported(c,imported)||
       Manual::Validate(c,local)!=Manual::Result::Loaded)return false;
    Overrides effective{};
    const bool manualOk=EffectiveManual(c,imported,local,effective);
    for(size_t id=0;id<=40;++id)if(!display[id][0]) {
        const auto& game=imported.game[id];const auto& grant=imported.grants[id];const auto& legacy=imported.legacy[id];
        const std::array<char,21>* stamp=nullptr;
        Provenance origin=Provenance::None;
        if(game[0]&&(!grant[0]||std::memcmp(game.data(),grant.data(),20)<=0)){
            stamp=&game;origin=Provenance::ImportedGame;
        }else if(grant[0]){stamp=&grant;origin=Provenance::ImportedGrant;}
        if(legacy[0]&&(!stamp||std::memcmp(legacy.data(),stamp->data(),20)<0)){
            stamp=&legacy;origin=Provenance::ImportedLegacy;
        }
        if(!stamp&&id!=0&&manualOk&&local[id].mode==Manual::Mode::Automatic&&
                imported.manual[id].mode==Manual::Mode::Unlocked) {
            stamp=&imported.manual[id].timestamp;origin=Provenance::ImportedManual;
        }
        if(stamp){std::memcpy(display[id],stamp->data(),21);if(provenance)(*provenance)[id]=origin;}
    }
    return manualOk;
}
inline void AddId(std::wstring& text,size_t id) {
    if(!text.empty())text+=L',';
    text+=std::to_wstring(id);
}
inline std::wstring PortableIds(const Imported& imported) {
    std::wstring text;
    for(size_t id=1;id<=40;++id)if(imported.game[id][0]||imported.grants[id][0]||imported.legacy[id][0])AddId(text,id);
    return text;
}
inline std::wstring CombinedManualIds(const Catalog& c,const Imported& imported,const Overrides& local) {
    Overrides effective{};
    if(!EffectiveManual(c,imported,local,effective)) {
        if(Manual::Validate(c,local)!=Manual::Result::Loaded)return {};
        effective=local; // same safe fallback as OverlayImported
    }
    std::wstring text;
    for(size_t id=1;id<=40;++id)if(effective[id].mode==Manual::Mode::Unlocked)AddId(text,id);
    return text;
}
inline std::string EffectiveText(const Catalog& c,const Imported& imported,const Overrides& local,bool includeClaimedPlatinum) {
    if(!ValidGameCatalog(c)||!ValidImported(c,imported)||
       Manual::Validate(c,local)!=Manual::Result::Loaded)return {};
    char display[Limit][21]{};
    OverlayImported(c,imported,local,display);
    if(!includeClaimedPlatinum)std::memset(display[0],0,21);
    Dates rows{};
    for(size_t id=0;id<Limit;++id)std::memcpy(rows[id].data(),display[id],21);
    std::string text="{\"unlocked\":";
    AppendDates(text,rows);text+="}\n";return text;
}
inline Result SyncCacheLocked(const fs::path& directory,const Catalog& c,const Imported& imported,
                              const Overrides& local,bool includeClaimedPlatinum) {
    const auto text=EffectiveText(c,imported,local,includeClaimedPlatinum);
    if(text.empty())return Result::Invalid;
    std::string current;
    auto read=ReadBytes(EffectivePath(directory),current);
    if(read==Result::Loaded&&current==text)return Result::Unchanged;
    if(read!=Result::Loaded&&read!=Result::Missing&&read!=Result::Invalid)return read;
    return AtomicPublish(EffectivePath(directory),text,true);
}
struct ImportLock {
    HANDLE value=INVALID_HANDLE_VALUE;
    ImportLock()=default;
    ImportLock(const ImportLock&)=delete;
    ~ImportLock(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};
inline Result Acquire(const fs::path& directory,ImportLock& lock) {
    std::error_code error;
    fs::create_directories(directory,error);
    if(error)return Result::IoError;
    const auto path=directory/L".portable-import.lock";
    lock.value=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(lock.value==INVALID_HANDLE_VALUE)
        return GetLastError()==ERROR_SHARING_VIOLATION?Result::Busy:Result::IoError;
    return Result::Loaded;
}
inline Result SyncEffective(const fs::path& directory,std::wstring_view gameId,const Catalog& c,
                            const Overrides& local,Imported* refreshed=nullptr,bool includeClaimedPlatinum=false) {
    if(!ValidTitleDirectory(directory,gameId)||!ValidGameCatalog(c)||
       Manual::Validate(c,local)!=Manual::Result::Loaded)return Result::Invalid;
    // Do not create a player's title directory merely to check a nonexistent cache.
    std::error_code ec;
    if(!fs::exists(directory,ec)){
        if(ec)return Result::IoError;
        if(refreshed)*refreshed={};
        return Result::Unchanged;
    }
    ImportLock lock;auto locked=Acquire(directory,lock);
    if(locked!=Result::Loaded)return locked;
    Imported imported{};
    const auto read=ReadImported(directory,gameId,c,imported);
    if(read!=Result::Missing&&read!=Result::Loaded)return read;
    if(read==Result::Missing&&!fs::exists(EffectivePath(directory),ec)){
        if(ec)return Result::IoError;
        if(refreshed)*refreshed={};
        return Result::Unchanged;
    }
    const auto result=SyncCacheLocked(directory,c,imported,local,includeClaimedPlatinum);
    if((result==Result::Saved||result==Result::Unchanged)&&refreshed)*refreshed=imported;
    return result;
}
// The store is authoritative; cache is disposable. Each publish is atomic,
// but an unavailable cache may need a second SyncEffective call. Do not expose
// the cache to runtime on SavedNeedsSync (it could contain earlier claims).
inline Result CommitLocked(const fs::path& directory,std::wstring_view gameId,const Catalog& c,
                           const Overrides& local,const Imported& staged,Result planned,
                           Imported& out,bool includeClaimedPlatinum) {
    if(planned==Result::Saved) {
        Pack p{};p.imported=staged;
        const auto text=Serialize(gameId,c,true,p);
        const auto written=AtomicPublish(ImportedPath(directory),text,true);
        if(written!=Result::Saved)return written;
    }
    const auto cache=SyncCacheLocked(directory,c,staged,local,includeClaimedPlatinum);
    if(cache!=Result::Saved&&cache!=Result::Unchanged) {
        if(planned==Result::Saved){out=staged;return Result::SavedNeedsSync;}
        return cache;
    }
    out=staged;return planned;
}
inline Result ImportClaims(const fs::path& directory,std::wstring_view gameId,const Catalog& c,
                           const Overrides& local,const Imported& incoming,Imported& out,bool includeClaimedPlatinum) {
    if(!ValidTitleDirectory(directory,gameId)||!ValidGameCatalog(c)||
       Manual::Validate(c,local)!=Manual::Result::Loaded)return Result::Invalid;
    Imported before{},staged{};
    auto read=ReadImported(directory,gameId,c,before);
    if(read!=Result::Missing&&read!=Result::Loaded)return read;
    auto planned=Merge(c,before,incoming,local,staged);
    if(planned!=Result::Saved&&planned!=Result::Unchanged)return planned;
    if(read==Result::Missing&&planned==Result::Unchanged){out=before;return Result::Unchanged;}
    ImportLock lock;auto locked=Acquire(directory,lock);
    if(locked!=Result::Loaded)return locked;
    read=ReadImported(directory,gameId,c,before);
    if(read!=Result::Missing&&read!=Result::Loaded)return read;
    planned=Merge(c,before,incoming,local,staged);
    if(planned!=Result::Saved&&planned!=Result::Unchanged)return planned;
    return CommitLocked(directory,gameId,c,local,staged,planned,out,includeClaimedPlatinum);
}
inline Result Import(const fs::path& source,const fs::path& directory,std::wstring_view gameId,
                     const Catalog& c,const Overrides& local,Imported& out,bool includeClaimedPlatinum=false) {
    std::string text;
    const auto read=ReadBytes(source,text);
    if(read!=Result::Loaded)return read;
    Pack p{};
    if(!Parse(text,gameId,c,false,p))return Result::Invalid;
    auto incoming=Incoming(p);
    if(Manual::Validate(c,incoming.manual)==Manual::Result::Guarded)return Result::Guarded;
    return ImportClaims(directory,gameId,c,local,incoming,out,includeClaimedPlatinum);
}
// Deliberate separate UI choice only: the v0 journal has NO GAME_ID to verify.
// A caller must explicitly identify the destination title, and import remains
// an unverified presentation backup even if source filename is unlocked.json.
inline Result ImportLegacyJournal(const fs::path& source,const fs::path& directory,std::wstring_view gameId,
                                  const Catalog& c,const Overrides& local,Imported& out,bool includeClaimedPlatinum=false) {
    std::string text;
    const auto read=ReadBytes(source,text);
    if(read!=Result::Loaded)return read;
    char rows[Limit][21]{};
    if(text.size()>16384||!trophy_file_parse(text.data(),text.size(),rows))return Result::Invalid;
    Imported incoming{};
    for(size_t id=0;id<Limit;++id)std::memcpy(incoming.legacy[id].data(),rows[id],21);
    return ImportClaims(directory,gameId,c,local,incoming,out,includeClaimedPlatinum);
}
inline Result Remove(const fs::path& directory,std::wstring_view gameId,const Catalog& c,const Overrides& local,
                     std::span<const unsigned char,Limit> mask,Imported& out,bool includeClaimedPlatinum=false) {
    if(!ValidTitleDirectory(directory,gameId)||!ValidGameCatalog(c)||
       Manual::Validate(c,local)!=Manual::Result::Loaded)return Result::Invalid;
    for(size_t id=0;id<Limit;++id)if(mask[id]>1||(mask[id]&&!c[id]))return Result::Invalid;
    Imported before{};
    auto read=ReadImported(directory,gameId,c,before);
    if(read==Result::Missing)return SyncEffective(directory,gameId,c,local,&out,includeClaimedPlatinum);
    if(read!=Result::Loaded)return read;
    ImportLock lock;auto locked=Acquire(directory,lock);
    if(locked!=Result::Loaded)return locked;
    read=ReadImported(directory,gameId,c,before);
    if(read!=Result::Missing&&read!=Result::Loaded)return read;
    auto staged=before;
    for(size_t id=0;id<Limit;++id)if(mask[id]) {
        staged.game[id]={};staged.grants[id]={};staged.legacy[id]={};staged.manual[id]={};
    }
    // Removal can always resolve a display conflict. Cache will omit any other
    // conflicting imported manual rows until local/manual quota is valid again.
    const auto planned=staged==before?Result::Unchanged:Result::Saved;
    return CommitLocked(directory,gameId,c,local,staged,planned,out,includeClaimedPlatinum);
}
}

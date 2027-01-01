// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Host-only presentation overrides. Never edits the authentic trophy journal,
// the game's guest trophy state, save data, or any PSN state.
#include "../gpu/shim/so5_achievements.h"
#include "../src/runtime_trophy_file.h"
#include <atomic>
#include <span>

namespace So5AchievementManual {
inline constexpr wchar_t FileName[]=L"catalog.json";
inline constexpr wchar_t LegacyFileName[]=L"catalogue.json";
enum class Mode { Automatic, Unlocked, Locked };
struct Override {
    Mode mode=Mode::Automatic;
    std::array<char,21> timestamp{};
    bool operator==(const Override&) const=default;
};
using Overrides=std::array<Override,So5Achievements::Limit>;
struct Change { int id; Mode mode; };
enum class Result { Missing, Loaded, Unchanged, Saved, Invalid, Guarded, Busy, IoError };
inline std::filesystem::path Path(const std::filesystem::path& directory) {
    return directory.empty()?std::filesystem::path{}:directory/FileName;
}

inline bool ValidTimestamp(const char* s) {
    if(s[20] || !trophy_timestamp_valid(s)) return false;
    const unsigned year=(s[0]-'0')*1000+(s[1]-'0')*100+(s[2]-'0')*10+s[3]-'0';
    const unsigned month=(s[5]-'0')*10+s[6]-'0',day=(s[8]-'0')*10+s[9]-'0';
    constexpr unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return year>0 && day<=days[month-1]+unsigned(month==2 && (year%4==0 && (year%100 || year%400==0)));
}
inline Result Validate(const So5Achievements::Catalog& catalog,const Overrides& states) {
    unsigned bronze_remaining=0,silver_remaining=0,unlocked=0;
    for(int id=0;id<So5Achievements::Limit;++id) {
        const auto& state=states[id];
        const char grade=catalog[id]?catalog[id]->grade:'\0';
        if(state.mode!=Mode::Automatic && state.mode!=Mode::Unlocked && state.mode!=Mode::Locked)
            return Result::Invalid;
        if(state.mode!=Mode::Automatic && grade!='B' && grade!='S' && grade!='G')
            return grade=='P'?Result::Guarded:Result::Invalid;
        if(state.mode==Mode::Unlocked) {
            if(!ValidTimestamp(state.timestamp.data())) return Result::Invalid;
            ++unlocked;
        } else {
            if(std::any_of(state.timestamp.begin(),state.timestamp.end(),[](char c){return c!=0;}))
                return Result::Invalid;
            if(grade=='B') ++bronze_remaining;
            if(grade=='S') ++silver_remaining;
        }
    }
    // Reserve real unlock opportunities. Only the manual state is counted:
    // legitimately earned trophies never become manual overrides by inference.
    if(unlocked && (bronze_remaining<2 || silver_remaining<1)) return Result::Guarded;
    return Result::Loaded;
}

// Strict v1 schema: {"version":1,"overrides":{"005":"locked",
// "006":"2026-12-31T12:31:00Z"}}. Omission means automatic.
inline bool Parse(std::string_view text,Overrides& out) {
    if(text.empty() || text.size()>16384) return false;
    Overrides parsed{};
    TrophyJson j{text.data(),text.data()+text.size()};
    if(!trophy_json_take(&j,'{') || !trophy_json_literal(&j,"\"version\"") ||
       !trophy_json_take(&j,':') || !trophy_json_literal(&j,"1") ||
       !trophy_json_take(&j,',') || !trophy_json_literal(&j,"\"overrides\"") ||
       !trophy_json_take(&j,':') || !trophy_json_take(&j,'{')) return false;
    trophy_json_space(&j);
    if(j.at<j.end && *j.at!='}') for(;;) {
        if(!trophy_json_take(&j,'"') || j.end-j.at<4) return false;
        int id=0;
        for(int i=0;i<3;++i) {
            if(*j.at<'0' || *j.at>'9') return false;
            id=id*10+(*j.at++-'0');
        }
        if(id>=So5Achievements::Limit || parsed[id].mode!=Mode::Automatic || *j.at++!='"' ||
           !trophy_json_take(&j,':') || !trophy_json_take(&j,'"')) return false;
        auto& state=parsed[id];
        if(j.end-j.at>=7 && std::memcmp(j.at,"locked\"",7)==0) {
            state.mode=Mode::Locked; j.at+=7;
        } else {
            if(j.end-j.at<21 || j.at[20]!='"') return false;
            std::memcpy(state.timestamp.data(),j.at,20);
            if(!ValidTimestamp(state.timestamp.data())) return false;
            state.mode=Mode::Unlocked; j.at+=21;
        }
        trophy_json_space(&j);
        if(j.at==j.end) return false;
        if(*j.at=='}') break;
        if(!trophy_json_take(&j,',')) return false;
    }
    if(!trophy_json_take(&j,'}') || !trophy_json_take(&j,'}')) return false;
    trophy_json_space(&j);
    if(j.at!=j.end) return false;
    out=parsed;
    return true;
}

inline constexpr size_t MaxDocumentBytes=512*1024;
inline constexpr size_t MaxTitleBytes=1024;
struct Identity {
    std::string installation_key,build_revision;
    bool operator==(const Identity&) const=default;
};
using LocalAuthorizations=std::array<std::array<char,21>,41>;
struct Document {
    Overrides states{};
    LocalAuthorizations owner_local{},natural_local{},legacy_local{};
    std::array<char,21> derived_platinum{};
    Identity identity;
    bool needs_rewrite=false;
};

inline bool ValidName(std::string_view name) {
    return !name.empty() && name.size()<=MaxTitleBytes &&
        name.find_first_not_of(' ')!=std::string_view::npos &&
        std::none_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}) &&
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0)>0;
}
inline bool ValidCanonical(const So5Achievements::Catalog& catalog) {
    unsigned entries=0;
    for(const auto& item:catalog) if(item) {
        if(std::string_view("PBGS").find(item->grade)==std::string_view::npos || !ValidName(item->name)) return false;
        ++entries;
    }
    return entries!=0;
}
inline bool ValidInstallationKey(std::string_view key) {
    bool letter=false,digit=false;
    if(key.size()!=32)return false;
    for(char c:key) {if(c>='A'&&c<='Z')letter=true;else if(c>='0'&&c<='9')digit=true;else return false;}
    return letter&&digit;
}
inline bool ValidBuildRevision(std::string_view revision) {
    return !revision.empty() && revision.size()<=128 &&
        revision.find_first_not_of(' ')!=std::string_view::npos &&
        std::all_of(revision.begin(),revision.end(),[](unsigned char c){return c>=32&&c<=126;});
}

// Installation identifier only, never a signing secret. Rejection sampling
// avoids modulo bias: 252 is the largest multiple of 36 below 256.
inline bool GenerateInstallationKey(std::string& out) {
    HMODULE library=GetModuleHandleW(L"advapi32.dll");
    const bool own=!library;
    if(own) library=LoadLibraryExW(L"advapi32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!library)return false;
    using Rng=BOOLEAN (WINAPI*)(PVOID,ULONG);
    const auto rng=reinterpret_cast<Rng>(GetProcAddress(library,"SystemFunction036"));
    std::string generated;
    constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if(rng) for(unsigned attempt=0;attempt<16 && generated.size()<32;++attempt) {
        unsigned char bytes[64];
        if(!rng(bytes,ULONG(sizeof(bytes))))break;
        for(const auto byte:bytes) if(byte<252) {
            generated+=alphabet[byte%36];
            if(generated.size()==32)break;
        }
    }
    if(own)FreeLibrary(library);
    if(!ValidInstallationKey(generated))return false;
    out=std::move(generated);
    return true;
}

inline bool ReadUnsigned(TrophyJson& j,unsigned& number,unsigned maximum) {
    trophy_json_space(&j);
    if(j.at==j.end || *j.at<'0' || *j.at>'9')return false;
    const bool zero=*j.at=='0';
    number=0;
    do {
        const unsigned digit=unsigned(*j.at++-'0');
        if(digit>maximum || number>(maximum-digit)/10)return false;
        number=number*10+digit;
        if(j.at==j.end || *j.at<'0'||*j.at>'9')break;
        if(zero)return false; // JSON does not accept a leading zero.
    }while(true);
    return true;
}
inline bool Hex4(TrophyJson& j,unsigned& value) {
    if(j.end-j.at<4)return false;
    value=0;
    for(unsigned count=0;count<4;++count) {
        const char c=*j.at++;
        unsigned digit;
        if(c>='0'&&c<='9')digit=unsigned(c-'0');
        else if(c>='A'&&c<='F')digit=unsigned(c-'A'+10);
        else if(c>='a'&&c<='f')digit=unsigned(c-'a'+10);
        else return false;
        value=(value<<4)|digit;
    }
    return true;
}
inline void AppendUtf8(std::string& s,unsigned value) {
    if(value<0x80)s+=char(value);
    else if(value<0x800){s+=char(0xc0|(value>>6));s+=char(0x80|(value&0x3f));}
    else if(value<0x10000) {
        s+=char(0xe0|(value>>12));s+=char(0x80|((value>>6)&0x3f));s+=char(0x80|(value&0x3f));
    } else {
        s+=char(0xf0|(value>>18));s+=char(0x80|((value>>12)&0x3f));
        s+=char(0x80|((value>>6)&0x3f));s+=char(0x80|(value&0x3f));
    }
}
inline bool ReadString(TrophyJson& j,std::string& result,size_t maximum) {
    if(!trophy_json_take(&j,'"'))return false;
    result.clear();
    while(j.at<j.end) {
        const unsigned char c=static_cast<unsigned char>(*j.at++);
        if(c=='"')return true;
        if(c<32)return false;
        if(c!='\\') result+=char(c);
        else {
            if(j.at==j.end)return false;
            switch(*j.at++) {
            case '"':result+='"';break;
            case '\\':result+='\\';break;
            case '/':result+='/';break;
            case 'b':result+='\b';break;
            case 'f':result+='\f';break;
            case 'n':result+='\n';break;
            case 'r':result+='\r';break;
            case 't':result+='\t';break;
            case 'u': {
                unsigned value;
                if(!Hex4(j,value))return false;
                if(value>=0xd800&&value<=0xdbff) {
                    unsigned low;
                    if(j.end-j.at<2||j.at[0]!='\\'||j.at[1]!='u')return false;
                    j.at+=2;
                    if(!Hex4(j,low)||low<0xdc00||low>0xdfff)return false;
                    value=0x10000+((value-0xd800)<<10)+(low-0xdc00);
                } else if(value>=0xdc00&&value<=0xdfff)return false;
                AppendUtf8(result,value);
                break;
            }
            default:return false;
            }
        }
        if(result.size()>maximum)return false;
    }
    return false;
}
inline void AppendJsonString(std::string& s,std::string_view value) {
    s+='"';
    for(char c:value) {
        if(c=='"'||c=='\\')s+='\\';
        s+=c; // validated input has no unescaped control characters.
    }
    s+='"';
}

inline bool ReadRecords(TrophyJson& j,const So5Achievements::Catalog& canonical,Document& parsed) {
    if(!trophy_json_take(&j,'['))return false;
    std::array<bool,So5Achievements::Limit> present{};
    trophy_json_space(&j);
    if(j.at<j.end&&*j.at!=']')for(;;) {
        if(!trophy_json_take(&j,'{'))return false;
        unsigned id=So5Achievements::Limit,fields=0;
        std::string name,state,stamp,ownerStamp,ownerState,naturalStamp,legacyStamp,derivedStamp;
        for(;;) {
            std::string field;
            if(!ReadString(j,field,32)||!trophy_json_take(&j,':'))return false;
            if(field=="id" && !(fields&1)) {
                if(!ReadUnsigned(j,id,So5Achievements::Limit-1))return false;
                fields|=1;
            }else if(field=="name" && !(fields&2)) {
                if(!ReadString(j,name,MaxTitleBytes)||!ValidName(name))return false;
                fields|=2;
            }else if(field=="state" && !(fields&4)) {
                if(!ReadString(j,state,16))return false;
                fields|=4;
            }else if(field=="unlockedAt" && !(fields&8)) {
                if(!ReadString(j,stamp,20)||stamp.size()!=20||!ValidTimestamp(stamp.c_str()))return false;
                fields|=8;
            }else if(field=="localAuthorizedAt" && !(fields&16)) {
                if(!ReadString(j,ownerStamp,20)||ownerStamp.size()!=20||!ValidTimestamp(ownerStamp.c_str()))return false;
                fields|=16;
            }else if(field=="localState" && !(fields&32)) {
                if(!ReadString(j,ownerState,16)||ownerState!="unlocked")return false;
                fields|=32;
            }else if(field=="naturalEarnedAt" && !(fields&64)) {
                if(!ReadString(j,naturalStamp,20)||naturalStamp.size()!=20||!ValidTimestamp(naturalStamp.c_str()))return false;
                fields|=64;
            }else if(field=="legacyUnverifiedAt" && !(fields&128)) {
                if(!ReadString(j,legacyStamp,20)||legacyStamp.size()!=20||!ValidTimestamp(legacyStamp.c_str()))return false;
                fields|=128;
            }else if(field=="derivedLocalPlatinumAt" && !(fields&256)) {
                if(!ReadString(j,derivedStamp,20)||derivedStamp.size()!=20||!ValidTimestamp(derivedStamp.c_str()))return false;
                fields|=256;
            }else return false;
            trophy_json_space(&j);
            if(j.at==j.end)return false;
            if(*j.at=='}'){++j.at;break;}
            if(!trophy_json_take(&j,','))return false;
        }
        if((fields&7)!=7 || id>=So5Achievements::Limit || !canonical[id] || present[id])return false;
        present[id]=true;
        // Identity is the integer ID, not the label. An official English metadata
        // refresh may improve a name; canonicalize it without losing its state.
        if(name!=canonical[id]->name)parsed.needs_rewrite=true;
        auto& current=parsed.states[id];
        if((fields&32)&&!(fields&16))return false;
        if(fields&16) {
            if(id>=parsed.owner_local.size()||id==0)return false;
            std::memcpy(parsed.owner_local[id].data(),ownerStamp.c_str(),21);
        }
        if(fields&64) {
            if(id>=parsed.natural_local.size())return false;
            std::memcpy(parsed.natural_local[id].data(),naturalStamp.c_str(),21);
        }
        if(fields&128) {
            if(id>=parsed.legacy_local.size())return false;
            std::memcpy(parsed.legacy_local[id].data(),legacyStamp.c_str(),21);
        }
        if(fields&256) {
            if(id!=0)return false;
            std::memcpy(parsed.derived_platinum.data(),derivedStamp.c_str(),21);
        }
        fields&=15;
        if(state=="automatic" && fields==7)current.mode=Mode::Automatic;
        else if(state=="locked" && fields==7)current.mode=Mode::Locked;
        else if(state=="unlocked" && fields==15) {
            current.mode=Mode::Unlocked;
            std::memcpy(current.timestamp.data(),stamp.c_str(),21);
        }else return false;
        trophy_json_space(&j);
        if(j.at==j.end)return false;
        if(*j.at==']')break;
        if(!trophy_json_take(&j,','))return false;
    }
    if(!trophy_json_take(&j,']'))return false;
    for(size_t id=0;id<present.size();++id)
        if(present[id]!=canonical[id].has_value())return false;
    return true;
}
inline bool ParseV2(std::string_view text,const So5Achievements::Catalog& canonical,Document& out) {
    if(text.empty()||text.size()>MaxDocumentBytes||!ValidCanonical(canonical))return false;
    TrophyJson j{text.data(),text.data()+text.size()};
    if(!trophy_json_take(&j,'{'))return false;
    Document parsed{};
    unsigned fields=0;
    for(;;) {
        std::string field;
        if(!ReadString(j,field,32)||!trophy_json_take(&j,':'))return false;
        if(field=="version" && !(fields&1)) {
            unsigned version;
            if(!ReadUnsigned(j,version,2)||version!=2)return false;
            fields|=1;
        }else if(field=="installationKey" && !(fields&2)) {
            if(!ReadString(j,parsed.identity.installation_key,32)||
               !ValidInstallationKey(parsed.identity.installation_key))return false;
            fields|=2;
        }else if(field=="buildRevision" && !(fields&4)) {
            if(!ReadString(j,parsed.identity.build_revision,128)||
               !ValidBuildRevision(parsed.identity.build_revision))return false;
            fields|=4;
        }else if(field=="trophies" && !(fields&8)) {
            if(!ReadRecords(j,canonical,parsed))return false;
            fields|=8;
        }else return false;
        trophy_json_space(&j);
        if(j.at==j.end)return false;
        if(*j.at=='}'){++j.at;break;}
        if(!trophy_json_take(&j,','))return false;
    }
    trophy_json_space(&j);
    if(fields!=15 || j.at!=j.end || Validate(canonical,parsed.states)!=Result::Loaded)return false;
    out=std::move(parsed);
    return true;
}

inline std::string Serialize(const So5Achievements::Catalog& canonical,const Overrides& states,
                             const Identity& identity,const LocalAuthorizations& owner={},
                             const LocalAuthorizations& natural={},const LocalAuthorizations& legacy={},
                             const std::array<char,21>& derived={}) {
    if(!ValidCanonical(canonical)||Validate(canonical,states)!=Result::Loaded||
       !ValidInstallationKey(identity.installation_key)||!ValidBuildRevision(identity.build_revision))return {};
    std::string text="{\n  \"version\": 2,\n  \"installationKey\": ";
    AppendJsonString(text,identity.installation_key);
    text+=",\n  \"buildRevision\": ";
    AppendJsonString(text,identity.build_revision);
    text+=",\n  \"trophies\": [\n";
    bool first=true;
    for(int id=0;id<So5Achievements::Limit;++id) if(canonical[id]) {
        const auto& state=states[id];
        if(!first)text+=",\n";
        first=false;
        text+="    {\"id\": "+std::to_string(id)+", \"name\": ";
        AppendJsonString(text,canonical[id]->name);
        text+=", \"state\": ";
        AppendJsonString(text,state.mode==Mode::Automatic?"automatic":state.mode==Mode::Locked?"locked":"unlocked");
        if(state.mode==Mode::Unlocked) {
            text+=", \"unlockedAt\": ";
            AppendJsonString(text,std::string_view(state.timestamp.data(),20));
        }
        if(id>0&&size_t(id)<owner.size()&&owner[id][0]) {
            if(!ValidTimestamp(owner[id].data()))return {};
            text+=", \"localState\": \"unlocked\", \"localAuthorizedAt\": ";
            AppendJsonString(text,std::string_view(owner[id].data(),20));
        }
        if(size_t(id)<natural.size()&&natural[id][0]) {
            if(!ValidTimestamp(natural[id].data()))return {};
            text+=", \"naturalEarnedAt\": ";AppendJsonString(text,std::string_view(natural[id].data(),20));
        }
        if(size_t(id)<legacy.size()&&legacy[id][0]) {
            if(!ValidTimestamp(legacy[id].data()))return {};
            text+=", \"legacyUnverifiedAt\": ";AppendJsonString(text,std::string_view(legacy[id].data(),20));
        }
        if(id==0&&derived[0]) {
            if(!ValidTimestamp(derived.data()))return {};
            text+=", \"derivedLocalPlatinumAt\": ";AppendJsonString(text,std::string_view(derived.data(),20));
        }
        text+='}';
    }
    text+="\n  ]\n}\n";
    return text.size()<=MaxDocumentBytes?text:std::string{};
}

inline Result ReadDocument(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,Document& out) {
    if(path.empty() || (path.filename()!=FileName && path.filename()!=LegacyFileName) || !ValidCanonical(canonical))return Result::Invalid;
    HANDLE input=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                             OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(input==INVALID_HANDLE_VALUE) {
        const DWORD error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND) {
            out={};
            return Result::Missing;
        }
        return error==ERROR_SHARING_VIOLATION?Result::Busy:Result::IoError;
    }
    LARGE_INTEGER size{};
    DWORD got=0;
    const bool stated=GetFileSizeEx(input,&size)!=FALSE;
    const bool bounded=stated && size.QuadPart>0 && size.QuadPart<=LONGLONG(MaxDocumentBytes);
    std::string body;
    if(bounded)try {body.resize(size_t(size.QuadPart));}catch(const std::exception&){CloseHandle(input);return Result::IoError;}
    const bool complete=bounded&&ReadFile(input,body.data(),DWORD(body.size()),&got,nullptr)&&got==body.size();
    CloseHandle(input);
    if(!stated || (bounded && !complete))return Result::IoError;
    if(!complete)return Result::Invalid;
    Document parsed{};
    if(Parse(body,parsed.states)) {
        // Legacy v1 uses only numeric IDs and timestamps; preserve all states.
        if(Validate(canonical,parsed.states)!=Result::Loaded)return Result::Invalid;
        parsed.needs_rewrite=true;
    }else if(!ParseV2(body,canonical,parsed))return Result::Invalid;
    out=std::move(parsed);
    return Result::Loaded;
}
inline Result Read(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                   Overrides& out,Identity* identity=nullptr) {
    Document parsed{};
    const auto result=ReadDocument(path,canonical,parsed);
    if(result==Result::Loaded||result==Result::Missing) {
        out=parsed.states;
        if(identity)*identity=std::move(parsed.identity);
    }
    return result;
}

inline bool TimestampNow(std::array<char,21>& stamp) {
    SYSTEMTIME now{};
    GetSystemTime(&now);
    const int n=snprintf(stamp.data(),stamp.size(),"%04u-%02u-%02uT%02u:%02u:%02uZ",
        unsigned(now.wYear),unsigned(now.wMonth),unsigned(now.wDay),
        unsigned(now.wHour),unsigned(now.wMinute),unsigned(now.wSecond));
    return n==20 && ValidTimestamp(stamp.data());
}

// Compute every change before persisting, retaining a timestamp when an unlock
// is repeated. Unknown IDs, Platinum and duplicate IDs cannot mutate a batch.
inline Result Plan(const So5Achievements::Catalog& catalog,const Overrides& before,
                   std::span<const Change> changes,Overrides& after) {
    if(Validate(catalog,before)!=Result::Loaded) return Result::Invalid;
    Overrides staged=before;
    std::array<bool,So5Achievements::Limit> seen{};
    for(const auto& change:changes) {
        if(change.id<0 || change.id>=So5Achievements::Limit ||
           seen[change.id] || !catalog[change.id]) return Result::Invalid;
        const char grade=catalog[change.id]->grade;
        if(grade=='P') return Result::Guarded;
        if(grade!='B' && grade!='S' && grade!='G') return Result::Invalid;
        if(change.mode!=Mode::Automatic && change.mode!=Mode::Unlocked && change.mode!=Mode::Locked)
            return Result::Invalid;
        seen[change.id]=true;
        auto& entry=staged[change.id];
        if(entry.mode==change.mode) continue;
        entry={};
        entry.mode=change.mode;
        if(entry.mode==Mode::Unlocked && !TimestampNow(entry.timestamp)) return Result::IoError;
    }
    const auto checked=Validate(catalog,staged);
    if(checked!=Result::Loaded) return checked;
    after=staged;
    return staged==before?Result::Unchanged:Result::Saved;
}

inline Result AtomicWrite(const std::filesystem::path& path,std::string_view text) {
    if(path.empty() || path.filename()!=FileName || text.empty() || text.size()>MaxDocumentBytes) return Result::Invalid;
    static std::atomic_uint sequence{};
    // Only delete the uniquely created temporary file after failed publication.
    const std::filesystem::path temporary=path.wstring()+L".so5-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(++sequence)+L".tmp";
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) return Result::IoError;
    DWORD wrote=0;
    bool complete=WriteFile(file,text.data(),DWORD(text.size()),&wrote,nullptr) && wrote==text.size() &&
        FlushFileBuffers(file);
    if(!CloseHandle(file)) complete=false;
    if(complete && MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        return Result::Saved;
    DeleteFileW(temporary.c_str());
    return Result::IoError;
}

// Re-read on disk under an exclusive, delete-on-close sidecar lock to prevent
// cooperating launcher instances from overwriting each other's edits.
struct CatalogueLock {
    HANDLE value=INVALID_HANDLE_VALUE;
    ~CatalogueLock(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    CatalogueLock()=default;
    CatalogueLock(const CatalogueLock&)=delete;
};
inline Result Acquire(const std::filesystem::path& path,CatalogueLock& lock) {
    std::error_code error;
    if(path.parent_path().empty())return Result::Invalid;
    std::filesystem::create_directories(path.parent_path(),error);
    if(error)return Result::IoError;
    const auto sidecar=path.wstring()+L".so5-manual.lock";
    lock.value=CreateFileW(sidecar.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(lock.value==INVALID_HANDLE_VALUE)
        return GetLastError()==ERROR_SHARING_VIOLATION?Result::Busy:Result::IoError;
    return Result::Loaded;
}
inline bool RefreshIdentity(Identity& identity,std::string_view buildRevision) {
    if(!ValidBuildRevision(buildRevision))return false;
    if(ValidInstallationKey(identity.installation_key)&&identity.build_revision==buildRevision)return true;
    std::string generated;
    for(unsigned attempt=0;attempt<3;++attempt) {
        if(!GenerateInstallationKey(generated))continue;
        if(generated!=identity.installation_key) {
            identity={std::move(generated),std::string(buildRevision)};
            return true;
        }
    }
    return false;
}
inline void PublishResult(Document& parsed,Overrides& out,Identity* identity) {
    out=parsed.states;
    if(identity)*identity=std::move(parsed.identity);
}

// Explicit refresh operation: materialize a new readable v2 catalogue, upgrade
// valid v1 data, refresh English titles or renew the installation identifier
// when the build revision changes. Invalid input is never silently replaced.
inline Result EnsureV2(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                       std::string_view buildRevision,Overrides& out,Identity* identity=nullptr) {
    if(!ValidBuildRevision(buildRevision))return Result::Invalid;
    if(path.filename()!=FileName)return Result::Invalid;
    // Rename old canonical name once; retain both unchanged if both are present.
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES) {
        const auto old=path.parent_path()/LegacyFileName;
        const DWORD attrs=GetFileAttributesW(old.c_str());
        if(attrs!=INVALID_FILE_ATTRIBUTES) {
            if(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return Result::Invalid;
            if(!MoveFileExW(old.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)&&
               GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return Result::IoError;
        }
    }
    Document observed{};
    auto read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded&&read!=Result::Missing)return read;
    if(read==Result::Loaded&&!observed.needs_rewrite&&observed.identity.build_revision==buildRevision) {
        PublishResult(observed,out,identity);
        return Result::Unchanged;
    }
    CatalogueLock lock;
    auto locked=Acquire(path,lock);
    if(locked!=Result::Loaded)return locked;
    read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded&&read!=Result::Missing)return read;
    if(read==Result::Loaded&&!observed.needs_rewrite&&observed.identity.build_revision==buildRevision) {
        PublishResult(observed,out,identity);
        return Result::Unchanged;
    }
    if(!RefreshIdentity(observed.identity,buildRevision))return Result::IoError;
    const auto result=AtomicWrite(path,Serialize(canonical,observed.states,observed.identity,observed.owner_local,observed.natural_local,observed.legacy_local,observed.derived_platinum));
    if(result==Result::Saved)PublishResult(observed,out,identity);
    return result;
}

// Renew the public installation identifier without changing any record. Used if
// the existing local machine binding is missing or fails validation.
inline Result RenewIdentity(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                            std::string_view buildRevision,Overrides& out,Identity& identity) {
    CatalogueLock lock;if(Acquire(path,lock)!=Result::Loaded)return Result::Busy;
    Document observed{};const auto read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded)return read;
    observed.identity.build_revision.clear();
    if(!RefreshIdentity(observed.identity,buildRevision))return Result::IoError;
    const auto result=AtomicWrite(path,Serialize(canonical,observed.states,observed.identity,observed.owner_local,observed.natural_local,observed.legacy_local,observed.derived_platinum));
    if(result==Result::Saved)PublishResult(observed,out,&identity);
    return result;
}

inline Result Apply(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                    std::span<const Change> changes,Overrides& out,std::string_view buildRevision,
                    Identity* identity=nullptr) {
    if(!ValidBuildRevision(buildRevision))return Result::Invalid;
    // Refuse malformed requests without even creating the title directory.
    Document observed{};
    Overrides preview{};
    auto read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded&&read!=Result::Missing)return read;
    auto planned=Plan(canonical,observed.states,changes,preview);
    if(planned!=Result::Saved&&planned!=Result::Unchanged)return planned;
    if(read==Result::Missing&&planned==Result::Unchanged) {
        PublishResult(observed,out,identity);
        return Result::Unchanged;
    }
    CatalogueLock lock;
    auto locked=Acquire(path,lock);
    if(locked!=Result::Loaded)return locked;
    read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded&&read!=Result::Missing)return read;
    planned=Plan(canonical,observed.states,changes,preview);
    if(planned!=Result::Saved&&planned!=Result::Unchanged)return planned;
    observed.states=preview;
    if(planned==Result::Unchanged && read==Result::Loaded&&!observed.needs_rewrite&&
       observed.identity.build_revision==buildRevision) {
        PublishResult(observed,out,identity);
        return Result::Unchanged;
    }
    if(!RefreshIdentity(observed.identity,buildRevision))return Result::IoError;
    const auto result=AtomicWrite(path,Serialize(canonical,observed.states,observed.identity,observed.owner_local,observed.natural_local,observed.legacy_local,observed.derived_platinum));
    if(result==Result::Saved)PublishResult(observed,out,identity);
    return result;
}


// A readable mirror of the authenticated local ledger. Never use this mirror
// alone to authorize state or to count a Platinum.
inline Result SyncOwnerMirror(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                              const LocalAuthorizations& owner) {
    Document observed{};
    auto read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded)return read;
    if(observed.owner_local==owner)return Result::Unchanged;
    CatalogueLock lock;if(Acquire(path,lock)!=Result::Loaded)return Result::Busy;
    read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded)return read;
    if(observed.owner_local==owner)return Result::Unchanged;
    observed.owner_local=owner;
    return AtomicWrite(path,Serialize(canonical,observed.states,observed.identity,observed.owner_local,observed.natural_local,observed.legacy_local,observed.derived_platinum));
}

inline Result SyncProgressMirror(const std::filesystem::path& path,const So5Achievements::Catalog& canonical,
                                 const TrophyJournal& journal) {
    Document observed{};LocalAuthorizations owner{},natural{},legacy{};
    for(size_t id=0;id<owner.size();++id) {
        if(id)std::memcpy(owner[id].data(),journal.authorized[id],21);
        std::memcpy(natural[id].data(),journal.natural[id],21);
        std::memcpy(legacy[id].data(),journal.legacy[id],21);
    }
    if(trophy_journal_all_natural(&journal)) {
        // The natural Platinum is derived from the latest natural award.
        for(size_t id=1;id<natural.size();++id)
            if(std::memcmp(natural[id].data(),natural[0].data(),20)>0)natural[0]=natural[id];
    }
    std::array<char,21> derived{};
    char effective[128][21]{};
    if(!natural[0][0]&&trophy_journal_qualified(&journal,effective,0))std::memcpy(derived.data(),effective[0],21);
    const auto same=[&](const Document& d){return d.owner_local==owner&&d.natural_local==natural&&d.legacy_local==legacy&&d.derived_platinum==derived;};
    auto read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded)return read;if(same(observed))return Result::Unchanged;
    CatalogueLock lock;if(Acquire(path,lock)!=Result::Loaded)return Result::Busy;
    read=ReadDocument(path,canonical,observed);
    if(read!=Result::Loaded)return read;if(same(observed))return Result::Unchanged;
    return AtomicWrite(path,Serialize(canonical,observed.states,observed.identity,owner,natural,legacy,derived));
}

// Call on a COPY of the real journal for presentation only. Applying the same
// overrides to every rendering of the journal yields stable UTC timestamps.
inline bool Overlay(const So5Achievements::Catalog& catalog,const Overrides& states,
                    char (&journal)[So5Achievements::Limit][21]) {
    if(Validate(catalog,states)!=Result::Loaded) return false;
    for(int id=0;id<So5Achievements::Limit;++id) {
        const auto& state=states[id];
        if(state.mode==Mode::Locked) std::memset(journal[id],0,sizeof(journal[id]));
        else if(state.mode==Mode::Unlocked) std::memcpy(journal[id],state.timestamp.data(),sizeof(journal[id]));
    }
    return true;
}
}

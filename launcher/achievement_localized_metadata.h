// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../gpu/shim/so5_local_trophies.h"
#include <windows.h>
#include <winhttp.h>
#include <boost/property_tree/json_parser.hpp>
#include <atomic>
#include <functional>
#include <sstream>
#include <vector>

namespace So5Achievements {
namespace LocalizedMetadata {
namespace fs=std::filesystem;
using Tree=boost::property_tree::ptree;
struct Locale { std::string_view tag, remote; };
inline constexpr Locale Locales[]={
    {"en","en-US"},{"es","es-ES"},{"pt","pt-PT"},{"pt-br","pt-BR"},
    {"it","it-IT"},{"de","de-DE"},{"ru","ru-RU"},{"zh-hans","zh-Hans"},
    {"zh-hant","zh-Hant"},{"ko","ko-KR"},{"ja","ja-JP"}};
inline constexpr auto Set="NPWR09715_00";
inline constexpr size_t MaxResponse=1024*1024;
inline std::string Canonical(std::string_view requested) {
    std::string tag(requested);
    for(char& c:tag) {
        if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
        if(c=='_')c='-';
    }
    if(tag=="zh-cn"||tag=="zh-sg")return "zh-hans";
    if(tag=="zh-tw"||tag=="zh-hk")return "zh-hant";
    if(tag=="fr-fr"||tag=="fr-ca")return "fr";
    if(tag=="en-us"||tag=="en-gb")return "en";
    for(const auto& l:Locales) {
        std::string remote(l.remote);
        for(char& c:remote) if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
        if(tag==remote)return std::string(l.tag);
    }
    return tag;
}
inline const Locale* Find(std::string_view requested) {
    const auto tag=Canonical(requested);
    for(const auto& l:Locales)if(l.tag==tag)return &l;
    return nullptr;
}
// Property-tree cannot distinguish JSON strings from numeric/boolean scalars;
// this is harmless for text-only output but relevant members must occur once.
inline const Tree* Field(const Tree& tree,std::string_view name) {
    const Tree* out=nullptr;
    for(const auto& [key,child]:tree)if(key==name) {
        if(out)return nullptr;
        out=&child;
    }
    return out;
}
inline std::optional<std::string> Scalar(const Tree& tree,std::string_view name) {
    const auto* value=Field(tree,name);
    if(!value||!value->empty())return std::nullopt;
    return value->data();
}
inline bool Equals(const Tree& tree,std::string_view name,std::string_view value) {
    const auto s=Scalar(tree,name);return s&&*s==value;
}
inline bool Array(const Tree& tree) {
    return tree.data().empty()&&std::all_of(tree.begin(),tree.end(),[](const auto& pair){return pair.first.empty();});
}
inline bool SafeUtf8(std::string_view value) {
    return !value.empty()&&value.size()<=3500&&
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0)>0;
}
inline std::optional<std::string> TsvText(const Tree& t,std::string_view key) {
    auto s=Scalar(t,key);
    if(!s||!SafeUtf8(*s))return std::nullopt;
    for(char& c:*s) {
        if(c=='\t'||c=='\n'||c=='\r')c=' ';
        else if(static_cast<unsigned char>(c)<32||c==127)return std::nullopt;
    }
    const auto nonspace=s->find_first_not_of(' ');
    if(nonspace==std::string::npos)return std::nullopt;
    return s;
}
inline char Grade(std::string_view type) {
    return type=="platinum"?'P':type=="gold"?'G':type=="silver"?'S':type=="bronze"?'B':'\0';
}
// Prevent excessive recursion before using the existing Boost parser.
inline bool BoundedDepth(std::string_view text) {
    if(text.empty()||text.size()>MaxResponse)return false;
    unsigned depth=0;bool quoted=false,escaped=false;
    for(const char c:text) {
        if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;}
        else if(c=='"')quoted=true;
        else if(c=='{'||c=='['){if(++depth>32)return false;}
        else if(c=='}'||c==']'){if(!depth)return false;--depth;}
    }
    return depth==0&&!quoted;
}
inline bool OfficialLanguage(const Tree& data,const Locale& locale) {
    if(!Equals(data,"display_language",locale.remote))return false;
    const auto* langs=Field(data,"available_languages");
    if(!langs||!Array(*langs))return false;
    unsigned matching=0;
    for(const auto& [key,lang]:*langs)if(Equals(lang,"language_code",locale.remote)) {
        if(!Equals(lang,"source","official"))return false;
        ++matching;
    }
    return matching==1;
}
// This function neither accesses the network nor mutates disk. Never copy player
// progress fields, accept user-contributed tips, or trust URLs found in a reply.
// Use PSN trophy IDs rather than PSRay database IDs or array position.
inline std::optional<std::string> Parse(std::string_view json,const Locale& locale) {
    if(!BoundedDepth(json))return std::nullopt;
    try {
        Tree root;std::istringstream input{std::string(json)};
        boost::property_tree::read_json(input,root);
        const auto* data=Field(root,"data");
        if(!data||!OfficialLanguage(*data,locale))return std::nullopt;
        const auto* set=Field(*data,"trophy_set");const auto* groups=Field(*data,"groups");
        if(!set||!Equals(*set,"np_communication_id",Set)||!groups||!Array(*groups)||groups->size()!=1)return std::nullopt;
        const auto& group=groups->front().second;
        if(!Equals(group,"psn_group_id","default"))return std::nullopt;
        const auto* records=Field(group,"trophies");
        if(!records||!Array(*records)||records->size()!=std::size(LocalTrophies))return std::nullopt;
        std::array<std::optional<std::pair<std::string,std::string>>,std::size(LocalTrophies)> strings;
        for(const auto& [key,t]:*records) {
            const auto psnId=Scalar(t,"psn_trophy_id"),type=Scalar(t,"type"),hidden=Scalar(t,"is_hidden");
            if(!psnId||!type||!hidden||!Equals(t,"np_communication_id",Set)||!Equals(t,"psn_group_id","default"))return std::nullopt;
            const auto id=Number(*psnId);
            if(id<0||id>=int(strings.size())||strings[size_t(id)]||Grade(*type)!=LocalTrophies[id].grade||
               (*hidden!="true"&&*hidden!="false")||(*hidden=="true")!=LocalTrophies[id].hidden)return std::nullopt;
            auto name=TsvText(t,"localized_name"),detail=TsvText(t,"localized_detail");
            if(!name||!detail||name->size()+detail->size()>3900)return std::nullopt;
            strings[size_t(id)]=std::make_pair(std::move(*name),std::move(*detail));
        }
        std::ostringstream result;
        result<<"PS4RT-TROPHIES\t1\nS\t0\t"<<Set<<"\tStar Ocean 5\tPSRay official metadata "<<locale.remote<<"\n";
        for(size_t id=0;id<strings.size();++id) {
            if(!strings[id])return std::nullopt;
            const auto& t=LocalTrophies[id];const auto& [name,detail]=*strings[id];
            result<<"T\t0\t"<<id<<'\t'<<t.grade<<"\t-1\t0\t"<<int(t.hidden)<<'\t'<<name<<'\t'<<detail<<'\n';
        }
        return result.str();
    }catch(const std::exception&){return std::nullopt;}
}
inline bool PlainPath(const fs::path& path) {
    const DWORD attrs=GetFileAttributesW(path.c_str());
    return attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&FILE_ATTRIBUTE_REPARSE_POINT);
}
struct Internet {
    HINTERNET value=nullptr;
    explicit Internet(HINTERNET h):value(h){}
    ~Internet(){if(value)WinHttpCloseHandle(value);}
    Internet(const Internet&)=delete;
    operator HINTERNET() const{return value;}
};
struct Reply { std::string text; bool stop=false; };
inline Reply Fetch(const Locale& locale) {
    // Explicit, documented public API. No account tokens, cookies, user IDs,
    // third-party redirect endpoints, background polling, or download of icon URLs.
    Internet session(WinHttpOpen(L"StarOcean5-Windows-Trophies/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.value)return {{},true};
    WinHttpSetTimeouts(session,4000,4000,4000,7000);
    Internet connection(WinHttpConnect(session,L"api.psray.net",INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection.value)return {{},true};
    const std::wstring path=L"/trophies/4101?lang="+std::wstring(locale.remote.begin(),locale.remote.end());
    Internet request(WinHttpOpenRequest(connection,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if(!request.value)return {{},true};
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD features=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))||
       !WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&features,sizeof(features)))return {{},true};
    constexpr wchar_t headers[]=L"Accept: application/json\r\n";
    if(!WinHttpSendRequest(request,headers,DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request,nullptr))return {{},true};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))return {{},true};
    if(status!=200)return {{},status==401||status==403||status==429||status>=500||(status>=300&&status<400)};
    std::string text;std::array<char,16384> buffer{};
    for(;;) {
        DWORD got=0;
        if(!WinHttpReadData(request,buffer.data(),DWORD(buffer.size()),&got))return {{},true};
        if(!got)break;
        if(got>MaxResponse-text.size())return {{},true};
        text.append(buffer.data(),got);
    }
    return {std::move(text),false};
}
}
inline std::filesystem::path OfficialMetadataPath(const std::filesystem::path& shared,std::string_view language) {
    const auto* locale=LocalizedMetadata::Find(language);
    if(shared.empty()||!locale)return {};
    return PreferredSharedCatalogPath(shared,std::wstring(locale->tag.begin(),locale->tag.end()));
}
inline std::filesystem::path LegacyOfficialMetadataPath(const std::filesystem::path& shared,std::string_view language) {
    const auto* locale=LocalizedMetadata::Find(language);
    if(shared.empty()||!locale)return {};
    return LegacySharedCatalogPath(shared,std::wstring(locale->tag.begin(),locale->tag.end()));
}
// This validates API provenance independently of the filename's native-title
// classification. PSRay official metadata for added locales is still stored
// under catalog-<tag>.tsv, not official-catalog-<tag>.tsv.
inline bool ValidOfficialCatalog(const std::filesystem::path& path) {
    if(path.empty()||!LocalizedMetadata::PlainPath(path))return false;
    std::error_code ec;
    const auto size=std::filesystem::file_size(path,ec);
    if(ec||size==0||size>LocalizedMetadata::MaxResponse)return false;
    const auto name=path.filename().string();
    const LocalizedMetadata::Locale* locale=nullptr;
    for(const auto& l:LocalizedMetadata::Locales) {
        if(path==OfficialMetadataPath(path.parent_path(),l.tag)||
           path==LegacyOfficialMetadataPath(path.parent_path(),l.tag)){locale=&l;break;}
    }
    if(!locale)return false;
    std::ifstream in(path,std::ios::binary);
    std::string first,second;
    if(!std::getline(in,first)||!std::getline(in,second)||
       first!="PS4RT-TROPHIES\t1"||
       second!="S\t0\tNPWR09715_00\tStar Ocean 5\tPSRay official metadata "+std::string(locale->remote))return false;
    const auto catalog=ReadCatalog(path);
    if(!catalog)return false;
    for(size_t id=0;id<catalog->size();++id) {
        if(id>=std::size(LocalTrophies)){if((*catalog)[id])return false;continue;}
        const auto& t=(*catalog)[id];const auto& expected=LocalTrophies[id];
        if(!t||t->grade!=expected.grade||t->hidden!=expected.hidden||
           t->name.size()+t->description.size()>3900||
           !LocalizedMetadata::SafeUtf8(t->name)||!LocalizedMetadata::SafeUtf8(t->description))return false;
    }
    return true;
}
namespace LocalizedMetadata {
inline std::optional<std::string> VerifiedCatalogBytes(const fs::path& path) {
    if(!ValidOfficialCatalog(path))return std::nullopt;
    std::error_code ec;const auto size=fs::file_size(path,ec);
    if(ec||size==0||size>MaxResponse)return std::nullopt;
    std::string body(static_cast<size_t>(size),'\0');
    std::ifstream input(path,std::ios::binary);
    if(!input.read(body.data(),std::streamsize(size))||input.peek()!=std::char_traits<char>::eof())return std::nullopt;
    return body;
}
inline bool Publish(const fs::path& target,std::string_view body) {
    if(target.empty()||body.empty()||body.size()>MaxResponse||!PlainPath(target.parent_path()))return false;
    if(ValidOfficialCatalog(target))return true;
    const DWORD existing=GetFileAttributesW(target.c_str());
    if(existing!=INVALID_FILE_ATTRIBUTES)return false; // Preserve any manually placed file.
    static std::atomic_uint serial{0};
    const fs::path stage=target.wstring()+L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(serial.fetch_add(1));
    HANDLE file=CreateFileW(stage.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    bool ok=WriteFile(file,body.data(),DWORD(body.size()),&written,nullptr)&&written==body.size()&&FlushFileBuffers(file);
    if(!CloseHandle(file))ok=false;
    if(ok)ok=MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH)!=0;
    // Stage path is unique and belongs only to this operation.
    if(!ok){DeleteFileW(stage.c_str());return false;}
    return ValidOfficialCatalog(target);
}
}
struct LocalizedMetadataResult {
    size_t imported=0,cached=0,unavailable=0,migrated=0;
    bool canceled=false;
    std::vector<std::string> failed;
};
using LocalizedMetadataProgress=std::function<bool(size_t,size_t)>;
// Run only in the preparation worker (never on the launch/trophy-tab hot path).
// Existing FR independently supplied by the user is intentionally not fetched,
// overwritten or marked official. Failed downloads leave local summaries intact.
inline LocalizedMetadataResult ImportOfficialMetadata(const std::filesystem::path& shared,
    const std::vector<std::string>& languages,const LocalizedMetadataProgress& progress={}) {
    LocalizedMetadataResult result;
    std::vector<const LocalizedMetadata::Locale*> chosen;
    for(const auto& tag:languages)if(const auto* l=LocalizedMetadata::Find(tag))
        if(std::find(chosen.begin(),chosen.end(),l)==chosen.end())chosen.push_back(l);
    if(progress&&!progress(0,chosen.size())){result.canceled=true;return result;}
    bool stop=false;size_t processed=0;
    for(const auto* l:chosen) {
        const auto target=OfficialMetadataPath(shared,l->tag);
        if(ValidOfficialCatalog(target))++result.cached;
        else {
            const auto previous=LegacyOfficialMetadataPath(shared,l->tag);
            if(auto old=LocalizedMetadata::VerifiedCatalogBytes(previous);old) {
                // Migration reuses validated bytes, without any API request or
                // deleting the old file. A user-supplied conflicting new file
                // remains untouched and the resolver can still use the old one.
                if(LocalizedMetadata::Publish(target,*old))++result.migrated;
                ++result.cached;
            } else {
                bool ok=false;
                std::error_code ec;
                const bool occupied=std::filesystem::exists(target,ec)||ec;
                if(!occupied&&!stop&&LocalizedMetadata::PlainPath(shared)) {
                    const auto reply=LocalizedMetadata::Fetch(*l);stop=reply.stop;
                    if(auto body=LocalizedMetadata::Parse(reply.text,*l); body)
                        ok=LocalizedMetadata::Publish(target,*body);
                }
                if(ok)++result.imported;
                else {++result.unavailable;result.failed.emplace_back(l->tag);}
            }
        }
        ++processed;
        if(progress&&!progress(processed,chosen.size())){result.canceled=true;break;}
    }
    return result;
}
inline LocalizedMetadataResult ImportOfficialMetadata(const std::filesystem::path& shared,
    const LocalizedMetadataProgress& progress={}) {
    std::vector<std::string> languages;
    for(const auto& l:LocalizedMetadata::Locales)languages.emplace_back(l.tag);
    return ImportOfficialMetadata(shared,languages,progress);
}
}

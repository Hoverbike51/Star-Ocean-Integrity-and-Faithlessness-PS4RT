// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

namespace So5GradeAssets {
namespace fs=std::filesystem;
enum class Style { Modern, Legacy };
struct Result {
    bool ok=false;
    bool cancelled=false;
    std::wstring detail;
    uint64_t retry_after_seconds=0;
    bool network_acquired=false;
    bool source_unavailable=false;
};
using Progress=std::function<bool(unsigned,unsigned)>;
inline constexpr unsigned PackSize=5;
inline constexpr size_t MaxPngBytes=8u*1024u*1024u;
inline constexpr std::array<const wchar_t*,PackSize> Names={
    L"platinum.png",L"gold.png",L"silver.png",L"bronze.png",L"hidden.png"};
inline constexpr std::array<const wchar_t*,PackSize> ModernURLs={
    L"/guides/18274/470bd2.png",L"/guides/18274/7186c5.png",L"/guides/18274/f179ed.png",
    L"/guides/18274/e61e35.png",L"/guides/18274/b9aedd.png"};
inline constexpr std::array<const wchar_t*,PackSize> LegacyURLs={
    L"/guides/18274/522ffa.png",L"/guides/18274/5a070c.png",L"/guides/18274/537fb9.png",
    L"/guides/18274/e8f659.png",L"/guides/18274/8ebd8c.png"};

inline fs::path ThemeFolder(const fs::path& shared,Style style) {
    if(shared.empty()) return {};
    return shared/L"PS_Trophy"/(style==Style::Legacy?L"Legacy":L"Modern");
}
inline fs::path Folder(const fs::path& shared,Style style) {
    return shared.empty()?fs::path{}:ThemeFolder(shared,style)/L"arts";
}
inline fs::path SoundFolder(const fs::path& shared,Style style) {
    return shared.empty()?fs::path{}:ThemeFolder(shared,style)/L"sfx";
}
inline const wchar_t* IconName(char grade,bool concealed=false) {
    const int id=concealed?4:grade=='P'?0:grade=='G'?1:grade=='S'?2:grade=='B'?3:-1;
    return id<0?nullptr:Names[static_cast<unsigned>(id)];
}
inline fs::path PathFor(const fs::path& shared,Style style,char grade,bool concealed=false) {
    const auto* name=IconName(grade,concealed);
    return !name||shared.empty()?fs::path{}:Folder(shared,style)/name;
}
inline const wchar_t* FallbackUrl(Style style,bool sound=false) {
    if(sound)return style==Style::Legacy?
        L"https://www.mediafire.com/file/s3uxdcynmlxpadh/V4_Trophy_SFX.zip":
        L"https://www.mediafire.com/file/k9xnmgtgy42jmdo/V5_Trophy_SFX.zip";
    return style==Style::Legacy?
        L"https://www.mediafire.com/file/hazqxlgrbhhlsei/Trophy_icons_Legacy.zip":
        L"https://www.mediafire.com/file/jvote1lpt0ob00w/Trophy_icons_modern.zip";
}
namespace Detail {
inline bool Dir(const fs::path& path) {
    if(path.empty()) return false;
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && (flags&FILE_ATTRIBUTE_DIRECTORY)!=0 &&
        (flags&FILE_ATTRIBUTE_REPARSE_POINT)==0;
}
inline bool PlainFile(const fs::path& path) {
    if(path.empty()) return false;
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && (flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))==0;
}
inline uint32_t Be32(const unsigned char* p) {
    return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|uint32_t(p[3]);
}
inline const std::array<uint32_t,256>& CrcTable() {
    static const auto table=[] {
        std::array<uint32_t,256> entries{};
        for(unsigned i=0;i<256;++i) {
            uint32_t c=i;
            for(unsigned bit=0;bit<8;++bit)c=(c>>1)^((c&1u)?0xedb88320u:0);
            entries[i]=c;
        }
        return entries;
    }();
    return table;
}
inline uint32_t Crc(const unsigned char* p,size_t size) {
    uint32_t crc=0xffffffffu;
    const auto& table=CrcTable();
    while(size--)crc=table[(crc^*p++)&255u]^(crc>>8);
    return crc^0xffffffffu;
}
// Validate complete PNG chunk structure, dimensions, data presence and every CRC.
// Pixel decoding stays with the launcher's existing GDI+ rasterization path.
inline bool PngValid(const std::vector<unsigned char>& b) {
    constexpr unsigned char sig[]={137,80,78,71,13,10,26,10};
    if(b.size()<57 || b.size()>MaxPngBytes || std::memcmp(b.data(),sig,8)!=0)return false;
    bool ihdr=false,plte=false,idat=false,idatEnded=false;
    uint64_t idatBytes=0;
    unsigned color=255;
    size_t off=8;
    unsigned chunks=0;
    while(off<=b.size()-12) {
        if(++chunks>4096)return false;
        const uint32_t length=Be32(b.data()+off);
        if(length>b.size()-off-12)return false;
        const auto* type=b.data()+off+4;
        const auto* data=type+4;
        if(Crc(type,size_t(length)+4)!=Be32(data+length))return false;
        for(unsigned n=0;n<4;++n)if(!((type[n]>='A'&&type[n]<='Z')||(type[n]>='a'&&type[n]<='z')))return false;
        if((type[2]&0x20)!=0)return false;
        const auto is=[&](const char* name){return std::memcmp(type,name,4)==0;};
        if(!ihdr && !is("IHDR"))return false;
        if(is("IHDR")){
            if(ihdr || length!=13)return false;
            const auto width=Be32(data),height=Be32(data+4);
            const unsigned depth=data[8];color=data[9];
            const bool validDepth=(color==0 && (depth==1||depth==2||depth==4||depth==8||depth==16)) ||
                (color==2 && (depth==8||depth==16)) ||
                (color==3 && (depth==1||depth==2||depth==4||depth==8)) ||
                ((color==4||color==6)&&(depth==8||depth==16));
            if(!width||!height||width>2048||height>2048||uint64_t(width)*height>4u*1024u*1024u||
               !validDepth||data[10]!=0||data[11]!=0||data[12]>1)return false;
            ihdr=true;
        } else if(is("PLTE")){
            if(plte||idat||color==0||color==4||!length||length>768||length%3)return false;
            plte=true;
        } else if(is("IDAT")){
            if(idatEnded||(color==3&&!plte))return false;
            idat=true;idatBytes+=length;
        } else if(is("IEND")){
            return length==0 && ihdr && idat && idatBytes>0 && off+12==b.size();
        } else {
            if((type[0]&0x20)==0)return false; // unknown critical chunk
            if(idat)idatEnded=true;
        }
        off+=12+length;
    }
    return false;
}
inline bool FileValid(const fs::path& path) {
    if(!PlainFile(path))return false;
    std::error_code ec;
    const auto size=fs::file_size(path,ec);
    if(ec||size<57||size>MaxPngBytes)return false;
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    return bool(in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size))) &&
        in.peek()==std::char_traits<char>::eof() && PngValid(bytes);
}
inline bool CompleteFolder(const fs::path& directory) {
    return Dir(directory)&&std::all_of(Names.begin(),Names.end(),[&](const auto* name){
        return FileValid(directory/name);
    });
}
struct InternetHandle {
    HINTERNET value=nullptr;
    explicit InternetHandle(HINTERNET handle=nullptr):value(handle){}
    ~InternetHandle(){if(value)WinHttpCloseHandle(value);}
    InternetHandle(const InternetHandle&)=delete;
    InternetHandle& operator=(const InternetHandle&)=delete;
    explicit operator bool() const{return value!=nullptr;}
};
inline std::wstring WinError(const wchar_t* operation) {
    return std::wstring(operation)+L" (WinHTTP/Windows "+std::to_wstring(GetLastError())+L")";
}
inline bool Continue(const Progress& progress,unsigned done) {
    return !progress||progress(done,PackSize);
}
inline Result FetchHttps(const wchar_t* host,const wchar_t* path,const wchar_t* mime,size_t minimum,size_t maximum,unsigned index,std::vector<unsigned char>& bytes,const Progress& progress) {
    bytes.clear();
    if(!Continue(progress,index))return {false,true,L"Cancelled."};
    InternetHandle session(WinHttpOpen(L"SO5PS4RT/TrophyIcons",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session)return {false,false,WinError(L"WinHttpOpen")};
    if(!WinHttpSetTimeouts(session.value,4000,5000,5000,8000))
        return {false,false,WinError(L"WinHttpSetTimeouts")};
    InternetHandle connection(WinHttpConnect(session.value,host,INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection)return {false,false,WinError(L"WinHttpConnect")};
    const wchar_t* accepts[]={mime,nullptr};
    InternetHandle request(WinHttpOpenRequest(connection.value,L"GET",path,nullptr,
        WINHTTP_NO_REFERER,accepts,WINHTTP_FLAG_SECURE));
    if(!request)return {false,false,WinError(L"WinHttpOpenRequest")};
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!WinHttpSetOption(request.value,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect)))
        return {false,false,WinError(L"WinHttpSetOption")};
    if(!WinHttpSendRequest(request.value,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.value,nullptr))return {false,false,WinError(L"HTTPS request")};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))
        return {false,false,WinError(L"HTTP status")};
    if(status!=200)return {false,false,L"HTTP "+std::to_wstring(status)};
    DWORD contentLength=0;size=sizeof(contentLength);
    if(WinHttpQueryHeaders(request.value,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&contentLength,&size,WINHTTP_NO_HEADER_INDEX)){
        if(contentLength<minimum||contentLength>maximum)return {false,false,L"Invalid download size."};
        bytes.reserve(contentLength);
    }else contentLength=0;
    const auto started=GetTickCount64();
    std::array<unsigned char,32768> chunk{};
    for(;;){
        if(!Continue(progress,index))return {false,true,L"Cancelled."};
        if(GetTickCount64()-started>30000)return {false,false,L"Download timed out."};
        DWORD received=0;
        if(!WinHttpReadData(request.value,chunk.data(),DWORD(chunk.size()),&received))
            return {false,false,WinError(L"WinHttpReadData")};
        if(received==0)break;
        if(received>maximum-bytes.size())return {false,false,L"Download exceeds size limit."};
        bytes.insert(bytes.end(),chunk.data(),chunk.data()+received);
    }
    if(contentLength&&contentLength!=bytes.size())return {false,false,L"Incomplete download."};
    if(bytes.size()<minimum)return {false,false,L"Invalid response size."};
    return {true,false,{}};
}
inline Result Fetch(Style style,unsigned index,std::vector<unsigned char>& bytes,const Progress& progress) {
    if(index>=PackSize)return {false,false,L"Invalid asset index."};
    const auto& paths=style==Style::Legacy?LegacyURLs:ModernURLs;
    auto result=FetchHttps(L"i.psnprofiles.com",paths[index],L"image/png",57,MaxPngBytes,index,bytes,progress);
    if(result.ok&&!PngValid(bytes))return {false,false,L"Invalid PNG response."};
    return result;
}
// The public download page is stable; its downloadButton URL is ephemeral.
// A page may name ONLY a numbered MediaFire download host and this pack's
// exact known file ID/name. Never execute page JS, follow redirects, or solve checks.
struct ArchiveAddress {
    std::wstring host,path;
    bool operator==(const ArchiveAddress&) const=default;
};
inline char LowerAscii(char ch) {return ch>='A'&&ch<='Z'?char(ch+('a'-'A')):ch;}
inline bool EqAscii(std::string_view a,std::string_view b) {
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){return LowerAscii(x)==LowerAscii(y);});
}
inline bool HtmlSpace(char ch) {return ch==' '||ch=='\t'||ch=='\r'||ch=='\n'||ch=='\f';}
inline bool AsciiAlpha(char ch) {return (ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z');}
inline bool UrlToken(char ch) {return AsciiAlpha(ch)||(ch>='0'&&ch<='9')||ch=='-'||ch=='_';}
inline std::optional<ArchiveAddress> CheckedMediaFireAddress(std::string_view url,Style style,bool sound=false) {
    constexpr std::string_view scheme="https://",prefix="download",suffix=".mediafire.com";
    if(url.size()>1024||!url.starts_with(scheme))return std::nullopt;
    url.remove_prefix(scheme.size());const auto slash=url.find('/');
    if(slash==url.npos)return std::nullopt;
    const auto host=url.substr(0,slash),path=url.substr(slash);
    if(!host.starts_with(prefix)||!host.ends_with(suffix)||host.size()<=prefix.size()+suffix.size())return std::nullopt;
    const auto number=host.substr(prefix.size(),host.size()-prefix.size()-suffix.size());
    if(number.empty()||number.size()>6||!std::all_of(number.begin(),number.end(),[](char c){return c>='0'&&c<='9';}))return std::nullopt;
    const auto endToken=path.find('/',1);
    if(endToken==path.npos||endToken<=1)return std::nullopt;
    const auto token=path.substr(1,endToken-1);
    if(token.size()<8||token.size()>512||!std::all_of(token.begin(),token.end(),UrlToken))return std::nullopt;
    const std::wstring_view page=FallbackUrl(style,sound);
    const auto suffix_path=page.substr(page.find(L"/file/")+5);
    const std::string expected(suffix_path.begin(),suffix_path.end());
    if(path.substr(endToken)!=expected)return std::nullopt;
    return ArchiveAddress{std::wstring(host.begin(),host.end()),std::wstring(path.begin(),path.end())};
}
inline size_t EndHtmlTag(std::string_view html,size_t pos) {
    char quote=0;
    for(;pos<html.size();++pos){const char c=html[pos];
        if(quote){if(c==quote)quote=0;}
        else if(c=='\''||c=='"')quote=c;
        else if(c=='>')return pos;
    }
    return html.npos;
}
struct DownloadAnchor {bool matches=false,valid=true;std::string_view href;};
inline DownloadAnchor ReadDownloadAnchor(std::string_view attrs) {
    DownloadAnchor out;bool seenId=false,seenHref=false,disabled=false;
    size_t i=0;
    while(i<attrs.size()){
        while(i<attrs.size()&&(HtmlSpace(attrs[i])||attrs[i]=='/'))++i;
        if(i==attrs.size())break;
        const auto start=i;
        while(i<attrs.size()&&!HtmlSpace(attrs[i])&&attrs[i]!='='&&attrs[i]!='/'&&attrs[i]!='\''&&attrs[i]!='"')++i;
        if(i==start){out.valid=false;break;}
        const auto name=attrs.substr(start,i-start);
        while(i<attrs.size()&&HtmlSpace(attrs[i]))++i;
        std::string_view value;
        if(i<attrs.size()&&attrs[i]=='='){
            ++i;while(i<attrs.size()&&HtmlSpace(attrs[i]))++i;
            if(i==attrs.size()){out.valid=false;break;}
            if(attrs[i]=='\''||attrs[i]=='"'){
                const char quote=attrs[i++];const auto end=attrs.find(quote,i);
                if(end==attrs.npos){out.valid=false;break;}
                value=attrs.substr(i,end-i);i=end+1;
            }else{
                const auto begin=i;while(i<attrs.size()&&!HtmlSpace(attrs[i]))++i;value=attrs.substr(begin,i-begin);
                if(value.find_first_of("<>'\"=`")!=value.npos){out.valid=false;break;}
            }
        }
        if(EqAscii(name,"id")){
            if(seenId)out.valid=false;
            seenId=true;out.matches|=value=="downloadButton";
        }else if(EqAscii(name,"href")){
            if(seenHref)out.valid=false;
            seenHref=true;out.href=value;
        }else if(EqAscii(name,"disabled")||EqAscii(name,"hidden")||
            (EqAscii(name,"aria-disabled")&&EqAscii(value,"true")))disabled=true;
    }
    out.valid=out.valid&&seenHref&&!disabled;
    return out;
}
inline constexpr size_t MaxMediaFirePageBytes=1024u*1024u;
inline std::optional<ArchiveAddress> PublicMediaFireDownload(std::string_view html,Style style,bool sound=false) {
    if(html.empty()||html.size()>MaxMediaFirePageBytes)return std::nullopt;
    size_t i=0;unsigned matching=0;std::optional<ArchiveAddress> answer;
    while((i=html.find('<',i))!=html.npos){
        if(html.substr(i).starts_with("<!--")){
            const auto end=html.find("-->",i+4);if(end==html.npos)return std::nullopt;i=end+3;continue;
        }
        size_t nameStart=i+1;bool closing=false;
        if(nameStart<html.size()&&html[nameStart]=='/'){++nameStart;closing=true;}
        if(nameStart==html.size())break;
        if(!AsciiAlpha(html[nameStart])){++i;continue;}
        auto nameEnd=nameStart;
        while(nameEnd<html.size()&&(AsciiAlpha(html[nameEnd])||(html[nameEnd]>='0'&&html[nameEnd]<='9')||html[nameEnd]=='-'||html[nameEnd]==':'))++nameEnd;
        const auto name=html.substr(nameStart,nameEnd-nameStart);
        if(nameEnd<html.size()&&!(HtmlSpace(html[nameEnd])||html[nameEnd]=='>'||html[nameEnd]=='/')){++i;continue;}
        const auto end=EndHtmlTag(html,nameEnd);if(end==html.npos)return std::nullopt;
        i=end+1;
        // Ignore raw text, not markup hidden inside a script/style/title/comment.
        if(!closing&&(EqAscii(name,"script")||EqAscii(name,"style")||EqAscii(name,"textarea")||EqAscii(name,"title"))){
            const auto closingPrefix=std::string("</")+std::string(name);
            auto at=html.find('<',i);
            while(at!=html.npos){const auto after=at+closingPrefix.size();
                if(EqAscii(html.substr(at,closingPrefix.size()),closingPrefix)&&after<html.size()&&
                   (HtmlSpace(html[after])||html[after]=='>'))break;
                at=html.find('<',at+1);
            }
            if(at==html.npos)return std::nullopt;
            const auto finish=EndHtmlTag(html,at+closingPrefix.size());if(finish==html.npos)return std::nullopt;i=finish+1;continue;
        }
        if(!closing&&EqAscii(name,"a")){
            const auto anchor=ReadDownloadAnchor(html.substr(nameEnd,end-nameEnd));
            if(anchor.matches){
                if(++matching!=1||!anchor.valid)return std::nullopt;
                answer=CheckedMediaFireAddress(anchor.href,style,sound);
                if(!answer)return std::nullopt;
            }
        }
    }
    return matching==1?answer:std::nullopt;
}
inline Result ResolveMediaFireArchive(Style style,bool sound,ArchiveAddress& address,const Progress& progress) {
    const std::wstring_view page=FallbackUrl(style,sound);
    constexpr std::wstring_view base=L"https://www.mediafire.com";
    if(!page.starts_with(base))return {false,false,L"Unexpected archive page."};
    const std::wstring path(page.substr(base.size()));
    std::vector<unsigned char> html;
    const auto fetched=FetchHttps(L"www.mediafire.com",path.c_str(),L"text/html",1,MaxMediaFirePageBytes,0,html,progress);
    if(!fetched.ok)return fetched;
    const auto found=PublicMediaFireDownload(std::string_view(reinterpret_cast<const char*>(html.data()),html.size()),style,sound);
    if(!found)return {false,false,L"Public MediaFire download link unavailable; use the browser."};
    address=*found;return {true,false,{}};
}
inline Result FetchMediaFireArchive(Style style,bool sound,size_t expected,std::vector<unsigned char>& bytes,const Progress& progress) {
    ArchiveAddress address;
    auto resolved=ResolveMediaFireArchive(style,sound,address,progress);
    if(!resolved.ok)return resolved;
    auto result=FetchHttps(address.host.c_str(),address.path.c_str(),L"*/*",expected,expected,0,bytes,progress);
    if(result.ok||result.cancelled)return result;
    // If MediaFire rotated the public URL between resolution and download,
    // resolve at most once more. Never retry a challenge or the same stale URL.
    ArchiveAddress refreshed;
    resolved=ResolveMediaFireArchive(style,sound,refreshed,progress);
    if(resolved.cancelled)return resolved;
    if(!resolved.ok||refreshed==address)return result;
    return FetchHttps(refreshed.host.c_str(),refreshed.path.c_str(),L"*/*",expected,expected,0,bytes,progress);
}
inline Result FetchIconArchive(Style style,size_t expected,std::vector<unsigned char>& bytes,const Progress& progress) {
    return FetchMediaFireArchive(style,false,expected,bytes,progress);
}
struct Staging {
    fs::path folder;
    ~Staging() {
        // Only our five fixed paths, never recursive removal or a destination folder.
        if(folder.empty()||!Dir(folder))return;
        for(const auto* name:Names) DeleteFileW((folder/name).c_str());
        RemoveDirectoryW(folder.c_str());
    }
};
inline bool CreateDirectorySafe(const fs::path& folder){
    std::error_code ec;
    fs::create_directories(folder,ec);
    return !ec&&Dir(folder);
}
// Fetcher injection is only for isolated tests; production uses the hardcoded HTTPS endpoints.
// Never replace an unrelated file, pre-existing partial/manual pack, or junction.
template<class Fetcher>
inline Result Install(const fs::path& shared,Style style,const Progress& progress,Fetcher&& fetch) {
    if(shared.empty())return {false,false,L"Invalid shared trophy directory."};
    if(!Continue(progress,0))return {false,true,L"Cancelled."};
    if(!CreateDirectorySafe(shared)||!CreateDirectorySafe(shared/L"PS_Trophy")||
       !CreateDirectorySafe(ThemeFolder(shared,style)))
        return {false,false,L"Cannot create shared trophy grade directory."};
    const auto destination=Folder(shared,style);
    const auto attrs=GetFileAttributesW(destination.c_str());
    const bool existed=attrs!=INVALID_FILE_ATTRIBUTES;
    if(existed&&!Dir(destination))
        return {false,false,L"Grade destination is not a plain directory."};
    if(existed&&CompleteFolder(destination)){
        if(!Continue(progress,PackSize))return {false,true,L"Cancelled."};
        return {true,false,L"Grade pack already complete."};
    }
    if(existed){
        std::error_code ec;
        const bool empty=fs::is_empty(destination,ec);
        if(ec||!empty)
            return {false,false,L"Existing incomplete/manual pack preserved; complete it manually or move it first."};
    }
    static std::atomic_uint serial{0};
    Staging staging;
    for(unsigned attempt=0;attempt<8&&staging.folder.empty();++attempt){
        auto path=destination.parent_path()/(L".so5-grade-stage-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial));
        if(CreateDirectoryW(path.c_str(),nullptr))staging.folder=std::move(path);
        else if(GetLastError()!=ERROR_ALREADY_EXISTS)return {false,false,WinError(L"Create staging directory")};
    }
    if(staging.folder.empty())return {false,false,L"Cannot allocate private staging folder."};
    for(unsigned index=0;index<PackSize;++index) {
        if(!Continue(progress,index))return {false,true,L"Cancelled."};
        std::vector<unsigned char> bytes;
        auto result=fetch(style,index,bytes,progress);
        if(!result.ok){
            if(!result.cancelled)result.detail=std::wstring(Names[index])+L": "+result.detail;
            return result;
        }
        if(!PngValid(bytes))return {false,false,std::wstring(Names[index])+L": Invalid PNG."};
        const auto path=staging.folder/Names[index];
        // Exclusive creation in the unique staging directory.
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return {false,false,WinError(L"Create staged PNG")};
        DWORD written=0;
        const bool ok=WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&
            written==bytes.size()&&FlushFileBuffers(file);
        CloseHandle(file);
        if(!ok||!FileValid(path))return {false,false,std::wstring(Names[index])+L": Cannot validate staged PNG."};
        // Completion callback while still in staging gives the caller one final cancellation point.
        if(!Continue(progress,index+1))return {false,true,L"Cancelled."};
    }
    if(!CompleteFolder(staging.folder))return {false,false,L"Staged pack verification failed."};
    // An explicitly empty destination may come from the user's open-folder button. Remove only
    // that empty directory (Windows refuses if a concurrent writer added anything), then publish.
    if(existed&&(!Dir(destination)||!RemoveDirectoryW(destination.c_str())))
        return {false,false,L"Grade folder changed while downloading; existing files preserved."};
    if(!MoveFileW(staging.folder.c_str(),destination.c_str())){
        const auto message=WinError(L"Publish grade pack");
        if(existed)CreateDirectoryW(destination.c_str(),nullptr);
        return {false,false,message};
    }
    staging.folder.clear();
    return {true,false,L"Five grade icons installed."};
}
} // namespace Detail
inline bool IsValidPng(const fs::path& path){
    try{return Detail::FileValid(path);}catch(...){return false;}
}
} // namespace So5GradeAssets

#include "achievement_grade_pack_secure.h"

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <algorithm>
#include <vector>
#include <fstream>
#include <miniz.h>
#include <array>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace So5Stream {
namespace fs=std::filesystem;
inline constexpr std::string_view Prefix="SO5_STREAM ";
inline constexpr std::array<std::string_view,2> Types{"state","perf"};
inline constexpr std::string_view Build="1.1.4-stream-qa3";
class Journal {
    fs::path directory_;
    std::mutex mutex_;
    FILE* file_{};
    size_t size_{},part_{};
    const size_t limit_,parts_;
    const ULONGLONG start_=GetTickCount64();
    unsigned dropped_{};
    std::string line_;
    bool discard_line_{},ready_{};
    bool OpenPart() {
        if(file_) {std::fclose(file_);file_=nullptr;}
        wchar_t name[40]{};
        std::swprintf(name,40,L"events-%02u.csv",unsigned(part_%parts_));
        const auto name_path=directory_/name;
        file_=_wfopen(name_path.c_str(),L"wb");
        if(!file_)return false;
        size_=0;
        constexpr const char header[]="utc,elapsed_ms,segment,event,a,b,c,d,e,f\n";
        size_=std::fwrite(header,1,sizeof(header)-1,file_);
        return size_==sizeof(header)-1 && std::fflush(file_)==0;
    }
    void WriteLocked(std::string_view event,const std::array<long long,6>& values,
                     ULONGLONG ticks) {
        if(!ready_)return;
        SYSTEMTIME s{};GetSystemTime(&s);
        char row[272]{};
        const int length=std::snprintf(row,sizeof(row),
            "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ,%llu,%zu,%.*s,%lld,%lld,%lld,%lld,%lld,%lld\n",
            unsigned(s.wYear),unsigned(s.wMonth),unsigned(s.wDay),unsigned(s.wHour),
            unsigned(s.wMinute),unsigned(s.wSecond),unsigned(s.wMilliseconds),
            ticks>=start_?ticks-start_:0,part_,int(event.size()),event.data(),
            values[0],values[1],values[2],values[3],values[4],values[5]);
        if(length<=0 || size_t(length)>=sizeof(row))return;
        if(size_+size_t(length)>limit_){++part_;ready_=OpenPart();if(!ready_)return;
            WriteLocked(event,values,ticks);return;}
        const auto written=std::fwrite(row,1,size_t(length),file_);
        if(written!=size_t(length) || std::fflush(file_)){ready_=false;return;}
        size_+=written;
    }
    void ParseLocked(std::string_view line) {
        if(!line.starts_with(Prefix))return;
        line.remove_prefix(Prefix.size());
        const auto separator=line.find(' ');
        if(separator==line.npos)return;
        const auto name=line.substr(0,separator);
        if(std::find(Types.begin(),Types.end(),name)==Types.end())return;
        line.remove_prefix(separator);
        std::array<long long,6> values{};
        for(auto& value:values){
            if(line.empty() || line.front()!=' ')return;
            line.remove_prefix(1);
            const auto [end,error]=std::from_chars(line.data(),line.data()+line.size(),value);
            if(error!=std::errc{} || value< -1 || value>0xffffffffLL)return;
            line.remove_prefix(size_t(end-line.data()));
        }
        if(!line.empty())return;
        WriteLocked(name,values,GetTickCount64());
    }
public:
    explicit Journal(const fs::path& base,size_t limit=1024*1024,size_t parts=8)
        :limit_(std::max(size_t(1024),limit)),parts_(std::clamp(parts,size_t(1),size_t(8))) {
        SYSTEMTIME s{};GetSystemTime(&s);
        wchar_t name[80]{};
        std::swprintf(name,80,L"session-%04u%02u%02u-%02u%02u%02u-%03u-%lu",
            unsigned(s.wYear),unsigned(s.wMonth),unsigned(s.wDay),unsigned(s.wHour),
            unsigned(s.wMinute),unsigned(s.wSecond),unsigned(s.wMilliseconds),GetCurrentProcessId());
        directory_=base/name;
        std::error_code ec;
        fs::create_directories(base,ec);
        if(ec || !fs::create_directory(directory_,ec) || ec)return;
        ready_=OpenPart();
        if(!ready_)return;
        if(auto* info=_wfopen((directory_/L"capture-info.txt").c_str(),L"wb")){
            std::fprintf(info,"SO5 capture format 1\nBuild: %.*s\nUTC and milliseconds since recorder start.\n",
                         int(Build.size()),Build.data());
            std::fputs("state: zone sequence, controlled actor ID, battle count, native manager phase, context gate, native scene flags\n"
                       "perf: unique game frames, span ms, largest interval ms, intervals >=100 ms, reserved, reserved\n"
                       "sample: total process CPU time ms, resident KiB, reserved, reserved, reserved, reserved\n"
                       "exit: Windows exit code (0 = normal); absent exit = incomplete session\n"
                       "Ring limit: 8 segments x 1 MiB; segment ordinal gives chronological order after rotation.\n"
                       "No raw console, input history, images, audio, saves, names of users or absolute paths.\n",info);
            std::fclose(info);
        }
        Record("start");
    }
    Journal(const Journal&)=delete;
    ~Journal(){if(file_)std::fclose(file_);}
    bool Ready(){std::lock_guard lock(mutex_);return ready_;}
    fs::path Directory() const{return directory_;}
    void Record(std::string_view event,const std::array<long long,6>& values={},ULONGLONG ticks=GetTickCount64()){
        std::lock_guard lock(mutex_);
        WriteLocked(event,values,ticks);
    }
    void Feed(std::string_view bytes) {
        std::lock_guard lock(mutex_);
        if(!ready_)return;
        for(char ch:bytes){
            if(ch=='\n'){
                if(!discard_line_){
                    if(!line_.empty() && line_.back()=='\r')line_.pop_back();
                    ParseLocked(line_);
                }
                line_.clear();discard_line_=false;
            }else if(!discard_line_){
                if(line_.size()==192){line_.clear();discard_line_=true;++dropped_;}
                else line_+=ch;
            }
        }
    }
};


inline bool PlainPath(const fs::path& path,bool directory) {
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(flags&FILE_ATTRIBUTE_DIRECTORY)==directory;
}
inline bool SessionName(std::string_view name) {
    if(name.size()<28 || name.size()>48 || !name.starts_with("session-"))return false;
    name.remove_prefix(8);
    for(const char c:name)if(c!='-' && (c<'0'||c>'9'))return false;
    return true;
}
inline std::string ReadCaptureFile(const fs::path& path,size_t limit) {
    std::error_code ec;
    if(!PlainPath(path,false))return {};
    const auto size=fs::file_size(path,ec);
    if(ec || !size || size>limit)return {};
    std::string data(static_cast<size_t>(size),'\0');
    std::ifstream input(path,std::ios::binary);
    if(!input.read(data.data(),static_cast<std::streamsize>(data.size())))return {};
    return data;
}
struct CaptureSegment { unsigned part{}; std::string bytes; };
inline fs::path Export(const fs::path& root,std::vector<fs::path> sessions) {
    const auto base=root/L"out"/L"stream-diagnostics";
    if(!PlainPath(base,true) || !PlainPath(base.parent_path(),true))return {};
    std::error_code ec;
    if(sessions.empty()){
        fs::path latest;
        for(fs::directory_iterator it(base,ec),end; !ec && it!=end;it.increment(ec)){
            const auto candidate=it->path();
            if(SessionName(candidate.filename().string()) && PlainPath(candidate,true) &&
               (latest.empty() || candidate.filename()>latest.filename()))latest=candidate;
        }
        if(latest.empty())return {};
        sessions.push_back(latest);
    }
    if(sessions.size()>8)sessions.erase(sessions.begin(),sessions.end()-8);
    struct Zip {
        mz_zip_archive value{};
        bool opened{};
        ~Zip(){if(opened)mz_zip_writer_end(&value);}
    } zip;
    if(!mz_zip_writer_init_heap(&zip.value,0,0))return {};
    zip.opened=true;
    const auto add=[&](const std::string& name,const std::string& bytes){
        return mz_zip_writer_add_mem(&zip.value,name.c_str(),bytes.data(),bytes.size(),MZ_BEST_SPEED)!=0;
    };
    constexpr std::string_view header="utc,elapsed_ms,segment,event,a,b,c,d,e,f\n";
    size_t included=0;
    for(const auto& session:sessions){
        const auto name=session.filename().string();
        if(session.parent_path()!=base || !SessionName(name)||!PlainPath(session,true))continue;
        std::vector<CaptureSegment> segments;
        for(unsigned i=0;i<8;++i){
            wchar_t filename[32]{};
            std::swprintf(filename,32,L"events-%02u.csv",i);
            auto data=ReadCaptureFile(session/filename,1024*1024);
            if(!std::string_view(data).starts_with(header))continue;
            const auto first=data.find(',',header.size());
            const auto second=first==data.npos?data.npos:data.find(',',first+1);
            const auto third=second==data.npos?data.npos:data.find(',',second+1);
            unsigned number{};
            if(third==data.npos)continue;
            const auto* begin=data.data()+second+1;
            const auto* end=data.data()+third;
            const auto parsed=std::from_chars(begin,end,number);
            if(parsed.ec!=std::errc{} || parsed.ptr!=end)continue;
            segments.push_back({number,std::move(data)});
        }
        if(segments.empty())continue;
        std::sort(segments.begin(),segments.end(),[](auto& a,auto& b){return a.part<b.part;});
        std::string events(header),perf(header);
        for(const auto& seg:segments){
            std::string_view rows(seg.bytes);rows.remove_prefix(header.size());
            for(auto nl=rows.find('\n');nl!=rows.npos;nl=rows.find('\n')){
                const auto row=rows.substr(0,nl+1);
                const auto a=row.find(','),b=a==row.npos?row.npos:row.find(',',a+1);
                const auto c=b==row.npos?row.npos:row.find(',',b+1);
                const auto d=c==row.npos?row.npos:row.find(',',c+1);
                if(d!=row.npos){
                    const auto type=row.substr(c+1,d-c-1);
                    if(type=="perf" || type=="sample")perf.append(row);
                    else if(type=="state" || type=="start" || type=="exit")events.append(row);
                }
                rows.remove_prefix(nl+1);
            }
        }
        const auto info=ReadCaptureFile(session/L"capture-info.txt",4096);
        if(!add(name+"/journal.csv",events)||!add(name+"/performances.csv",perf)||
           (!info.empty()&&!add(name+"/capture-info.txt",info)))return {};
        ++included;
    }
    if(!included)return {};
    void* memory=nullptr;size_t bytes{};
    if(!mz_zip_writer_finalize_heap_archive(&zip.value,&memory,&bytes))return {};
    struct FreeZip {void* ptr;~FreeZip(){mz_free(ptr);}} free{memory};
    const auto output=root/L"out"/L"stream-exports";
    fs::create_directories(output,ec);
    if(ec || !PlainPath(output,true))return {};
    const auto result=output/(L"SO5-Diagnostic-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64())+L".zip");
    const auto partial=fs::path(result.wstring()+L".part");
    std::ofstream file(partial,std::ios::binary|std::ios::trunc);
    file.write(static_cast<const char*>(memory),static_cast<std::streamsize>(bytes));
    file.close();
    if(!file){fs::remove(partial,ec);return {};}
    fs::rename(partial,result,ec);
    if(ec){fs::remove(partial,ec);return {};}
    return result;
}

}

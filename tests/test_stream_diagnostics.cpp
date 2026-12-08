// SPDX-License-Identifier: GPL-2.0-or-later
#include "../launcher/stream_diagnostics.h"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok,const char* label){if(!ok)throw std::runtime_error(label);}
std::string member(const So5Stream::fs::path& zip_path,const std::string& name){
    const auto bytes=So5Stream::ReadCaptureFile(zip_path,8*1024*1024);
    mz_zip_archive zip{};
    require(mz_zip_reader_init_mem(&zip,bytes.data(),bytes.size(),0)!=0,"read archive");
    struct Close {mz_zip_archive& zip;~Close(){mz_zip_reader_end(&zip);}} close{zip};
    size_t size{};
    void* data=mz_zip_reader_extract_file_to_heap(&zip,name.c_str(),&size,0);
    require(data!=nullptr,"extract archive member");
    struct Free {void* ptr;~Free(){mz_free(ptr);}} free{data};
    return {static_cast<const char*>(data),size};
}
}
int main(int argc,char** argv){
    try {
        require(argc==2,"pass a new output directory");
        namespace fs=So5Stream::fs;
        const fs::path root=fs::absolute(argv[1]) / ("run-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
        require(!fs::exists(root),"output directory already exists");
        const auto base=root/"out"/"stream-diagnostics";
        fs::path normal,recovered;
        {
            So5Stream::Journal journal(base,1024,3);
            require(journal.Ready(),"journal open");
            normal=journal.Directory();
            auto now=GetTickCount64();
            for(unsigned index=1;index<=720;++index){
                journal.Record("sample",{index,1024},now+index*30000ULL);
            }
            journal.Feed("SO5_STREAM state 8 1 0");
            journal.Feed(" 2 0 64\r\nseparator\n");
            journal.Feed("SO5_STREAM state 1337 0 0 0 0 0 raw-private-text\n");
            journal.Feed("SO5_STREAM invalid 1337 0 0 0 0 0\n");
            journal.Feed("SO5_STREAM perf 1800 30000 21 0 0 0\n");
            journal.Feed(std::string(4096,'P')+"\n");
            journal.Record("exit",{0},now+21601000ULL);
        }
        unsigned parts=0;
        for(auto& file:fs::directory_iterator(normal)){
            if(file.path().filename().string().starts_with("events-")){
              ++parts; require(file.file_size()<=1024,"segment size bound");
            }
        }
        require(parts==3,"ring retention limit");
        const auto archive=So5Stream::Export(root,{normal});
        require(!archive.empty(),"archive export");
        auto events=member(archive,normal.filename().string()+"/journal.csv");
        auto perf=member(archive,normal.filename().string()+"/performances.csv");
        require(events.contains(",state,8,1,0,2,0,64\n"),"fragmented state event");
        require(events.contains(",exit,0,0,0,0,0,0\n"),"clean exit event");
        require(!events.contains(",state,1337,")&&!events.contains("raw-private-text"),"non-telemetry excluded");
        require(!events.contains(",perf,")&&!perf.contains(",state,"),"split journal and performance");
        require(perf.contains(",perf,1800,30000,21,0,0,0\n"),"frame stats present");
        require(perf.contains(",sample,720,1024,0,0,0,0\n"),"latest CPU/memory sample");
        {
            So5Stream::Journal journal(base);
            require(journal.Ready(),"interrupted journal open");
            recovered=journal.Directory();
            journal.Feed("SO5_STREAM state 3 2 0 2 0 64\n");
            // No synthetic exit marker: a launcher recovering partial data has no one to write it.
        }
        const auto recovery=So5Stream::Export(root,{recovered});
        require(!recovery.empty(),"incomplete-session export");
        events=member(recovery,recovered.filename().string()+"/journal.csv");
        require(events.contains(",state,3,2,0,2,0,64\n")&&!events.contains(",exit,"),"incomplete session stays incomplete");
        std::cout<<"PASS: simulated six hours, rotation, filtering, CSV separation, incomplete-session recovery\n";
        return 0;
    } catch (const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <utility>

namespace So5StreamEvents {
inline bool Enabled() {
    static const bool result=[] {
        const auto* v=std::getenv("SO5_STREAM_DIAGNOSTICS");
        return v && v[0]=='1' && v[1]=='\0';
    }();
    return result;
}
struct Event { const char* type{}; std::array<long long,6> data{}; };
class Writer {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::array<Event,512> queue_{};
    size_t read_{},count_{};
    bool stop_{};
    std::thread worker_;
    void Loop() {
        for(;;){
            Event e;
            {
                std::unique_lock lock(mutex_);
                cv_.wait(lock,[this]{return stop_||count_;});
                if(!count_)return;
                e=queue_[read_];read_=(read_+1)%queue_.size();--count_;
            }
            const auto& d=e.data;
            std::printf("SO5_STREAM %s %lld %lld %lld %lld %lld %lld\n",
                e.type,d[0],d[1],d[2],d[3],d[4],d[5]);
            std::fflush(stdout);
        }
    }
public:
    Writer():worker_([this]{Loop();}){}
    ~Writer(){
        {std::lock_guard lock(mutex_);stop_=true;}
        cv_.notify_one();
        if(worker_.joinable())worker_.join();
    }
    void Push(const Event& e) noexcept {
        {
            std::unique_lock lock(mutex_,std::try_to_lock);
            if(!lock || stop_ || count_==queue_.size())return;
            queue_[(read_+count_)%queue_.size()]=e;++count_;
        }
        cv_.notify_one();
    }
};
inline void Submit(const Event& e) noexcept {
    try {
        static Writer writer;
        writer.Push(e);
    } catch(...) {} // Diagnostics never stop the game.
}
}

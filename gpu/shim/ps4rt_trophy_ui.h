// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>
#include "so5_achievements.h"

namespace Ps4RtTrophyUi {
constexpr int Count=41;
enum class Style { Generic, Legacy, Modern };
struct Event { int id; bool imported; };
struct Frame { Event event; int64_t elapsed; int64_t total; bool started; };
inline int64_t Duration(bool imported) { return imported?1750:3500; }
inline float Ease(float value) {
    const float t=std::clamp(value,0.f,1.f);
    return t*t*(3-2*t);
}
inline float Opacity(const Frame& f) {
    const auto fade=f.event.imported?150.f:300.f;
    return Ease(float(f.elapsed)/fade)*Ease(float(f.total-f.elapsed)/fade);
}
inline int GradeIndex(char grade) {
    switch(grade) {case 'P':return 0; case 'G':return 1; case 'S':return 2; case 'B':return 3;default:return 4;}
}
inline std::vector<int> ParseIdList(std::string_view text) {
    std::vector<int> ids;
    if(text.size()>164) return ids;
    while(!text.empty()) {
        const auto comma=text.find(',');
        const auto item=text.substr(0,comma);
        int id=-1;
        auto [end,error]=std::from_chars(item.data(),item.data()+item.size(),id);
        if(error!=std::errc{} || end!=item.data()+item.size() || id<0 || id>=Count ||
            std::find(ids.begin(),ids.end(),id)!=ids.end()) return {};
        ids.push_back(id);
        if(comma==text.npos) break;
        text.remove_prefix(comma+1);
        if(text.empty()) return {};
    }
    return ids;
}

// A single local-runtime notification per pending ID; no animation time is
// consumed by loading screens, the pause menu or save/IME dialogs.
class Queue {
    std::mutex mutex_;
    std::atomic<bool> pending_{};
    std::deque<Event> queued_;
    std::optional<Event> active_;
    int64_t elapsed_{},last_tick_{};
public:
    bool Push(int id,bool imported) {
        if(id<0 || id>=Count) return false;
        std::scoped_lock lock(mutex_);
        if((active_ && active_->id==id) || std::any_of(queued_.begin(),queued_.end(),[id](const Event& e){return e.id==id;}))return false;
        queued_.push_back({id,imported}); pending_=true; return true;
    }
    bool Pending() const { return pending_.load(std::memory_order_relaxed); }
    std::optional<Frame> Tick(int64_t now,bool visible,Event* completed=nullptr) {
        if(completed)*completed={-1,false};
        std::scoped_lock lock(mutex_);
        if(!visible){last_tick_=0;return std::nullopt;}
        if(active_ && last_tick_) elapsed_+=std::clamp<int64_t>(now-last_tick_,0,100);
        last_tick_=now;
        if(active_ && elapsed_>=Duration(active_->imported)) {
            if(completed)*completed=*active_;
            active_.reset();
        }
        bool started=false;
        if(!active_ && !queued_.empty()) {
            active_=queued_.front(); queued_.pop_front(); elapsed_=0; started=true;
        }
        if(!active_) {pending_=false;last_tick_=0;return std::nullopt;}
        return Frame{*active_,elapsed_,Duration(active_->imported),started};
    }
};
}

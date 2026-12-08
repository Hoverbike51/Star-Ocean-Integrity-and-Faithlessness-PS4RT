#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>

namespace Ps4RtPortalFade {
inline std::atomic<std::uint64_t> requested{0},acknowledged{0},preview_heartbeat_ms{0};
inline std::atomic<std::uint64_t> map_epoch{0};
inline constexpr std::uint64_t DeferredFadeMs=400, DeferredTimeoutMs=1000;
inline constexpr std::uint64_t LoadChoiceTicketBit=std::uint64_t{1}<<63;
constexpr std::uint64_t HandoffGraceMs(std::uint64_t ticket) {
    // Loads run native preparation before the 3D framebuffer disappears.
    // 6s is a fail-open bound; normal completion follows the actual render gap.
    return (ticket & LoadChoiceTicketBit) ? 6000 : 650;
}
constexpr bool FreshPreview(std::uint64_t now,std::uint64_t heartbeat) {
    return heartbeat && now>=heartbeat && now-heartbeat<=500;
}
inline std::uint64_t ClockMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
enum class Release {Wait, Run, Cancel};
constexpr Release DecideLoadChoice(std::uint64_t awaited,std::uint64_t black,
                                   std::uint64_t age) {
    return (awaited && awaited==black) || age>=DeferredTimeoutMs
        ? Release::Run : Release::Wait;
}
constexpr Release Decide(bool context_same,std::uint64_t awaited,std::uint64_t black,
                         std::uint64_t age) {
    if(!context_same) return Release::Cancel;
    return (awaited && awaited==black && age>=DeferredFadeMs) || age>=DeferredTimeoutMs
        ? Release::Run : Release::Wait;
}
// A host-sized image can still contain the guest's centred fallback over
// stale wide margins. During loss of scene ownership, never prime the
// delayed queue (or replace the snapshot) from that unproven image.
// Hold only a few candidates: a persistent, legitimate menu must remain usable.
struct GuardedHandoff {
    static constexpr unsigned MaxCandidates=3;
    unsigned uncertain=0;
    constexpr bool Hold(bool enabled,bool eligible,bool proven,bool ready) {
        if (!enabled || !eligible || proven || !ready) {
            uncertain=0;
            return false;
        }
        if (uncertain>=MaxCandidates) return false;
        ++uncertain;
        return true;
    }
};
struct LookAhead {
    static constexpr unsigned Delay=3, Slots=Delay+1;
    unsigned next=0, filled=0;
    struct Indices {unsigned store,show;};
    constexpr unsigned Reset() {*this={};return Delay;}
    constexpr Indices Push() {
        const unsigned store=next;
        // While priming, repeat the first safe frame so time never jumps
        // backwards when the full three-frame delay takes over.
        const unsigned show=filled<Delay ? 0 : (next+Slots-Delay)%Slots;
        next=(next+1)%Slots;
        if(filled<Delay)++filled;
        return {store,show};
    }
};
constexpr float DeferredLight(std::uint64_t elapsed) {
    if(elapsed>=DeferredFadeMs)return 0.f;
    const float p=float(elapsed)/float(DeferredFadeMs);
    return 1.f-p*p*(3.f-2.f*p);
}
// Keep presentation dark until the destination is known, rather than
// trusting a transient host render during teardown of the old scene.
struct Continuity {
    static constexpr unsigned ConfirmFrames=6, FadeBackMs=200;
    std::uint64_t ticket=0,source_epoch=0,start=0,released=0,reveal=0;
    unsigned confirmations=0;
    bool saw_gap=false;
    struct Result {bool hold=false;float light=1.f;std::uint64_t ack=0;};
    constexpr Result Update(std::uint64_t now,std::uint64_t pending,std::uint64_t epoch,
                            bool preview,bool proven,float scene_light) {
        if(pending) {
            if(pending!=ticket) { *this={}; ticket=pending; source_epoch=epoch; start=now; }
            // A save chooser sits above the game compositor. Do not reveal the
            // underlying menu or a stale snapshot between confirm and blackout.
            if (pending & LoadChoiceTicketBit) return {false,0.f,pending};
            const float light=preview ? DeferredLight(now-start) : 0.f;
            return {light>0.f && preview,light,now-start>=DeferredFadeMs ? pending : 0};
        }
        if(!ticket)return {};
        if(!released)released=now;
        const auto age=now-released;
        const bool different_map=epoch>source_epoch;
        saw_gap|=scene_light<1.f;
        if(different_map && proven && scene_light>=1.f)++confirmations;
        else {confirmations=0;reveal=0;}
        if(confirmations>=ConfirmFrames) {
            if(!reveal)reveal=now;
            const auto dt=now-reveal;
            if(dt<FadeBackMs)return {false,1.f-DeferredLight(dt*2),0};
            *this={};
            return {};
        }
        const auto grace=HandoffGraceMs(ticket);
        if(!different_map && !saw_gap && age>grace && proven && preview) {
            const auto dt=age-grace;
            if(dt<FadeBackMs)return {true,1.f-DeferredLight(dt*2),0};
            *this={};
            return {};
        }
        // Unrecognized destination or failed rendering must never leave the screen black forever.
        if(age>=grace+6000) { *this={}; return {}; }
        return {false,0.f,0};
    }
};
struct Phase {
    static constexpr std::uint64_t FadeMs=200, WaitForGapMs=650;
    std::uint64_t begin_ms=0;
    bool running=false, saw_gap=false;
    struct Result {bool hold;float light;};
    constexpr Result Update(std::uint64_t now,bool signal,bool can_hold,float renderer_light) {
        if (!running && (signal || renderer_light<1.f)) {
            running=true;
            begin_ms=now;
            saw_gap=false;
        }
        if (!running) return {false,renderer_light};
        saw_gap|=renderer_light<1.f;
        const auto age=now-begin_ms;
        if(age<FadeMs) {
            const float p=float(age)/float(FadeMs);
            return can_hold ? Result{true,1.f-p*p*(3.f-2.f*p)} : Result{false,0.f};
        }
        if(saw_gap) {
            if(renderer_light>=1.f) running=false;
            return {false,renderer_light};
        }
        if(age<WaitForGapMs) return {false,0.f};
        if(age<WaitForGapMs+FadeMs) return {false,float(age-WaitForGapMs)/float(FadeMs)};
        running=false;
        return {false,1.f};
    }
};
}
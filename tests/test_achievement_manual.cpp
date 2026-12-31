// SPDX-License-Identifier: GPL-2.0-or-later
#include "../launcher/achievement_manual.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <vector>

using namespace So5AchievementManual;
namespace fs=std::filesystem;
constexpr std::string_view BuildA="1.2.0-dev+1e1c48c",BuildB="1.2.0-dev+next";
static std::string contents(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static void write(const fs::path& path,std::string_view value) {
    std::ofstream out(path,std::ios::binary);
    assert(out.write(value.data(),std::streamsize(value.size())));
}
int main() {
    So5Achievements::Catalog catalog{};
    // 1 Platinum, 4 bronze, 3 silver, 1 gold.
    for(const auto [id,grade]:std::array<std::pair<int,char>,9>{{{0,'P'},{1,'B'},{2,'B'},
           {3,'B'},{4,'B'},{5,'S'},{6,'S'},{7,'S'},{8,'G'}}})
        catalog[id]=So5Achievements::Entry{grade,id==2,"Fixture","Fixture",{}};
    const auto directory=fs::temp_directory_path()/("so5-achievement-manual-test-"+
        std::to_string(GetCurrentProcessId())+"-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(directory));
    const auto path=Path(directory);
    const auto genuine=directory/So5Achievements::JournalName;
    constexpr std::string_view journal_bytes="{\"unlocked\":{\"002\":\"2025-01-02T03:04:05Z\"}}\n";
    write(genuine,journal_bytes);
    Overrides original{},states{};
    assert(Read(path,catalog,states)==Result::Missing && states==original);
    assert(Path({}).empty());
    assert(Apply(genuine,catalog,std::array{Change{1,Mode::Unlocked}},states,BuildA)==Result::Invalid);

    Identity identity{};
    auto apply=[&](auto changes) { return Apply(path,catalog,changes,states,BuildA,&identity); };
    assert(apply(std::array{Change{0,Mode::Unlocked}})==Result::Guarded && !fs::exists(path));
    assert(apply(std::array{Change{0,Mode::Locked}})==Result::Guarded && !fs::exists(path));
    assert(apply(std::array{Change{1,Mode::Unlocked},Change{2,Mode::Locked},Change{5,Mode::Unlocked}})==Result::Saved);
    assert(states[1].mode==Mode::Unlocked && ValidTimestamp(states[1].timestamp.data()));
    const auto first_stamp=states[1].timestamp;
    const auto first_file=contents(path);
    assert(ValidInstallationKey(identity.installation_key) && identity.build_revision==BuildA);
    Overrides loaded{};
    Identity loaded_identity{};
    assert(Read(path,catalog,loaded,&loaded_identity)==Result::Loaded && loaded==states && loaded_identity==identity);
    assert(apply(std::array{Change{1,Mode::Unlocked}})==Result::Unchanged);
    assert(states[1].timestamp==first_stamp && contents(path)==first_file);
    const auto before=states;
    assert(apply(std::array{Change{8,Mode::Unlocked},Change{3,Mode::Unlocked},Change{4,Mode::Unlocked}})==Result::Guarded);
    assert(states==before && contents(path)==first_file);
    assert(apply(std::array{Change{6,Mode::Unlocked},Change{7,Mode::Unlocked}})==Result::Guarded);
    assert(apply(std::array{Change{1,Mode::Locked},Change{1,Mode::Unlocked}})==Result::Invalid);
    assert(apply(std::array{Change{-1,Mode::Locked}})==Result::Invalid);
    assert(apply(std::array{Change{127,Mode::Locked}})==Result::Invalid);
    assert(apply(std::array{Change{128,Mode::Locked}})==Result::Invalid);
    assert(apply(std::array{Change{3,Mode(99)}})==Result::Invalid);
    assert(states==before && contents(path)==first_file);
    assert(apply(std::array{Change{3,Mode::Unlocked},Change{6,Mode::Unlocked},Change{8,Mode::Unlocked}})==Result::Saved);
    assert(apply(std::array{Change{1,Mode::Automatic},Change{4,Mode::Unlocked}})==Result::Saved);
    assert(states[1].mode==Mode::Automatic && !states[1].timestamp[0]);
    assert(states[4].mode==Mode::Unlocked);
    const auto fixture_read=[&](char (&journal)[128][21]) {
        assert(trophy_file_read(genuine.c_str(),journal)==TROPHY_FILE_UNCHANGED);
    };
    char journal[128][21]{};
    fixture_read(journal);
    assert(journal[2][0]);
    assert(Overlay(catalog,states,journal));
    assert(!journal[2][0] && journal[3][0] && journal[8][0]);
    assert(std::memcmp(journal[3],states[3].timestamp.data(),21)==0);
    fixture_read(journal);
    assert(journal[2][0] && !journal[3][0] && contents(genuine)==journal_bytes);
    assert(apply(std::array{Change{2,Mode::Automatic}})==Result::Saved);
    assert(Overlay(catalog,states,journal));
    assert(journal[2][0]);

    // Bad data is not partially applied and is never silently overwritten.
    const std::vector<std::string> bad={
        "", "{", "{\"version\":2,\"overrides\":{}}",
        "{\"version\":1,\"overrides\":{\"001\":\"locked\",\"001\":\"locked\"}}",
        "{\"version\":1,\"overrides\":{\"999\":\"locked\"}}",
        "{\"version\":1,\"overrides\":{\"001\":\"2025-02-29T03:04:05Z\"}}",
        "{\"version\":1,\"overrides\":{\"000\":\"locked\"}}",
        "{\"version\":1,\"overrides\":{\"001\":\"2025-01-02T03:04:05Z\",\"002\":\"2025-01-02T03:04:05Z\",\"003\":\"2025-01-02T03:04:05Z\"}}",
        "{\"version\":1,\"overrides\":{\"001\":\"bogus\"}}",
        "{\"version\":1,\"overrides\":{}} trailing",std::string(16385,'x')};
    const auto snapshot=states;
    for(const auto& bytes:bad) {
        write(path,bytes);
        assert(Read(path,catalog,states)==Result::Invalid && states==snapshot);
        assert(apply(std::array{Change{1,Mode::Automatic}})==Result::Invalid);
        assert(contents(path)==bytes && states==snapshot && contents(genuine)==journal_bytes);
    }
    write(path,Serialize(catalog,snapshot,identity));
    // Cooperating external instance owns lock: no mutation or destructive retry.
    const fs::path sidecar=path.wstring()+L".so5-manual.lock";
    HANDLE lock=CreateFileW(sidecar.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    assert(lock!=INVALID_HANDLE_VALUE);
    const auto snapshot_file=contents(path);
    assert(apply(std::array{Change{1,Mode::Locked}})==Result::Busy);
    assert(contents(path)==snapshot_file && states==snapshot);
    assert(CloseHandle(lock));
    // Per-title isolation and whitespace acceptance.
    const auto other=directory/L"CUSA03246";
    assert(Apply(Path(other),catalog,std::array{Change{8,Mode::Unlocked}},loaded,BuildA)==Result::Saved);
    assert(contents(path)==snapshot_file && contents(genuine)==journal_bytes);
    assert(Parse(" { \"version\" : 1 , \"overrides\" : {} }\r\n",loaded));
    assert(loaded==Overrides{});
    // Real SO5 grade totals, exact reserve and attempted platinum exploit.
    So5Achievements::Catalog full_catalog{};
    full_catalog[0]=So5Achievements::Entry{'P',false,"Platinum","Fixture",{}};
    for(int id=1;id<=40;++id)
        full_catalog[id]=So5Achievements::Entry{id<=22?'B':id<=38?'S':'G',false,"Fixture","Fixture",{}};
    const auto full_dir=directory/L"CUSA03219";
    const auto full_path=Path(full_dir);
    std::vector<Change> all_non_platinum, permitted;
    for(int id=1;id<=40;++id) {
        all_non_platinum.push_back({id,Mode::Unlocked});
        if(id!=21 && id!=22 && id!=38) permitted.push_back({id,Mode::Unlocked});
    }
    Overrides full{};
    assert(Apply(full_path,full_catalog,all_non_platinum,full,BuildA)==Result::Guarded);
    assert(!fs::exists(full_dir) && full==Overrides{});
    assert(Apply(full_path,full_catalog,permitted,full,BuildA)==Result::Saved);
    const auto exact_reserve=contents(full_path);
    for(const int id:{21,22,38,0}) {
        assert(Apply(full_path,full_catalog,std::array{Change{id,Mode::Unlocked}},full,BuildA)==Result::Guarded);
        assert(contents(full_path)==exact_reserve);
    }
    char display[128][21]{};
    assert(Overlay(full_catalog,full,display));
    assert(!display[0][0] && !display[21][0] && !display[22][0] && !display[38][0]);
    unsigned displayed=0;
    for(const auto& row:display) displayed+=row[0]!=0;
    assert(displayed==37);
    // Even if genuine reserved trophies arrive later, the local edit overlay
    // must not synthesize a Platinum or write any of its display timestamps.
    for(const int id:{21,22,38}) std::memcpy(display[id],"2025-01-02T03:04:05Z",21);
    assert(Overlay(full_catalog,full,display) && !display[0][0]);
    std::memcpy(display[0],"2025-01-02T03:04:05Z",21);
    assert(Overlay(full_catalog,full,display) && display[0][0]);
    const auto good=full;
    full[0].mode=Mode::Unlocked;
    std::memcpy(full[0].timestamp.data(),"2026-01-02T03:04:05Z",21);
    std::memset(display,0,sizeof(display));
    assert(!Overlay(full_catalog,full,display) && !display[0][0] && !display[1][0]);
    full=good;
    // The existing authentic import parser must reject catalogue.json outright.
    char imported[128][21]{};
    assert(trophy_file_read(full_path.c_str(),imported)==TROPHY_FILE_INVALID);
    assert(contents(genuine)==journal_bytes && !fs::exists(full_dir/So5Achievements::JournalName));
    assert(fs::remove(full_path));
    assert(fs::remove(full_dir));

    // V1 migration preserves every ID and timestamp, upgrades to a readable
    // canonical English catalog, and rotates only when the build changes.
    const auto migration=directory/L"CUSA01722";
    assert(fs::create_directory(migration));
    const auto migrated=Path(migration);
    constexpr std::string_view legacy=R"({"version":1,"overrides":{"002":"locked","003":"2025-01-02T03:04:05Z"}})";
    write(migrated,legacy);
    Overrides migrated_states{};
    Identity migrated_identity{"stale","stale"};
    assert(Read(migrated,catalog,migrated_states,&migrated_identity)==Result::Loaded);
    assert(migrated_identity==Identity{} && contents(migrated)==legacy);
    assert(migrated_states[2].mode==Mode::Locked && migrated_states[3].mode==Mode::Unlocked);
    const auto legacy_states=migrated_states;
    assert(EnsureV2(migrated,catalog,BuildA,migrated_states,&migrated_identity)==Result::Saved);
    assert(migrated_states==legacy_states && ValidInstallationKey(migrated_identity.installation_key));
    assert(migrated_identity.build_revision==BuildA);
    const auto migrated_file=contents(migrated);
    assert(migrated_file.find("\"version\": 2")!=std::string::npos);
    assert(migrated_file.find("\"id\": 0")!=std::string::npos && migrated_file.find("\"id\": 8")!=std::string::npos);
    assert(migrated_file.find("\"state\": \"automatic\"")!=std::string::npos);
    assert(migrated_file.find("\"unlockedAt\": \"2025-01-02T03:04:05Z\"")!=std::string::npos);
    const auto migration_key=migrated_identity.installation_key;
    const auto before_migration_identity=migrated_identity;
    assert(EnsureV2(migrated,catalog,BuildA,migrated_states,&migrated_identity)==Result::Unchanged);
    assert(contents(migrated)==migrated_file && migrated_identity==before_migration_identity);
    assert(Apply(migrated,catalog,std::array{Change{3,Mode::Unlocked}},migrated_states,BuildA,
                 &migrated_identity)==Result::Unchanged);
    assert(contents(migrated)==migrated_file && migrated_identity.installation_key==migration_key);
    assert(Apply(migrated,catalog,std::array{Change{8,Mode::Unlocked}},migrated_states,BuildA,
                 &migrated_identity)==Result::Saved);
    assert(migrated_identity.installation_key==migration_key && migrated_states[3]==legacy_states[3]);
    const auto before_title_change=migrated_states;
    // A changed official English label does not reassign the ID or erase progress.
    auto better_english=catalog;
    better_english[3]->name="The \"English\" name \\ revised \xe2\x98\x85";
    assert(Read(migrated,better_english,migrated_states,&migrated_identity)==Result::Loaded);
    assert(migrated_states==before_title_change && migrated_identity.installation_key==migration_key);
    assert(EnsureV2(migrated,better_english,BuildA,migrated_states,&migrated_identity)==Result::Saved);
    const auto refreshed_title=contents(migrated);
    assert(refreshed_title.find("The \\\"English\\\" name \\\\ revised \xe2\x98\x85")!=std::string::npos);
    assert(migrated_states==before_title_change && migrated_identity.installation_key==migration_key);
    assert(Read(migrated,better_english,migrated_states,&migrated_identity)==Result::Loaded);
    assert(EnsureV2(migrated,better_english,BuildA,migrated_states,&migrated_identity)==Result::Unchanged);
    assert(EnsureV2(migrated,better_english,BuildB,migrated_states,&migrated_identity)==Result::Saved);
    assert(migrated_identity.build_revision==BuildB && ValidInstallationKey(migrated_identity.installation_key));
    assert(migrated_identity.installation_key!=migration_key && migrated_states==before_title_change);
    const auto rotated=migrated_identity;
    const auto rotated_file=contents(migrated);
    assert(EnsureV2(migrated,better_english,BuildB,migrated_states,&migrated_identity)==Result::Unchanged);
    assert(contents(migrated)==rotated_file && migrated_identity==rotated);
    assert(Apply(migrated,better_english,std::array{Change{2,Mode::Automatic}},migrated_states,BuildB,
                 &migrated_identity)==Result::Saved);
    assert(migrated_identity==rotated && migrated_states[3]==legacy_states[3]);
    assert(trophy_file_read(migrated.c_str(),imported)==TROPHY_FILE_INVALID);

    // Empty v1 upgrade, fresh catalogue and independent title identifiers.
    const auto fresh_dir=directory/L"CUSA03567";
    const auto fresh=Path(fresh_dir);
    Identity fresh_identity{};
    assert(EnsureV2(fresh,catalog,BuildA,loaded,&fresh_identity)==Result::Saved);
    assert(loaded==Overrides{} && ValidInstallationKey(fresh_identity.installation_key));
    assert(fresh_identity.installation_key!=migration_key && fresh_identity.installation_key!=rotated.installation_key);
    const auto empty_v2=contents(fresh);
    write(fresh,R"({"version":1,"overrides":{}})");
    assert(EnsureV2(fresh,catalog,BuildA,loaded,&fresh_identity)==Result::Saved && loaded==Overrides{});
    assert(contents(fresh).find("\"id\": 8")!=std::string::npos);

    // Malformed v2 must not mutate bytes or cached states/identity. A valid
    // v2 title may be escaped in JSON; its identity continues to be the ID.
    auto mutate=[](std::string input,std::string_view from,std::string_view to) {
        const auto position=input.find(from);assert(position!=std::string::npos);
        input.replace(position,from.size(),to);return input;
    };
    const auto valid_v2=contents(migrated);
    const auto stable_states=migrated_states;
    const auto stable_identity=migrated_identity;
    const std::vector<std::string> bad_v2={
        mutate(valid_v2,rotated.installation_key,"invalid"),
        mutate(valid_v2,"\"buildRevision\": ","\"other\": "),
        mutate(valid_v2,"\"id\": 0","\"id\": 1"),
        mutate(valid_v2,"\"id\": 0","\"id\": 128"),
        mutate(valid_v2,"\"id\": 0","\"id\": 00"),
        mutate(valid_v2,"\"state\": \"automatic\"","\"state\": \"locked\""), // Platinum
        mutate(valid_v2,"\"state\": \"automatic\"","\"state\": \"automatic\", \"unlockedAt\": \"2025-01-02T03:04:05Z\""),
        mutate(valid_v2,"\"name\": \"Fixture\"","\"name\": \"\\ud800\""),
        mutate(valid_v2,"\"name\": \"Fixture\"","\"name\": \"\\u0000\""),
        mutate(valid_v2,"\"name\": \"Fixture\"","\"name\": \"Fixture\", \"id\": 0"),
        mutate(valid_v2,"\"name\": \"Fixture\"","\"name\": false"),
        mutate(valid_v2,"\"name\": \"Fixture\"","\"name\": \"\""),
        mutate(valid_v2,"\"version\": 2","\"version\": 3"),
        mutate(valid_v2,"\"version\": 2","\"version\": 2, \"version\": 2"),
        std::string(MaxDocumentBytes+1,'x')};
    for(const auto& bytes:bad_v2) {
        write(migrated,bytes);
        assert(Read(migrated,better_english,migrated_states,&migrated_identity)==Result::Invalid);
        assert(EnsureV2(migrated,better_english,BuildB,migrated_states,&migrated_identity)==Result::Invalid);
        assert(Apply(migrated,better_english,std::array{Change{8,Mode::Automatic}},migrated_states,BuildB,
                     &migrated_identity)==Result::Invalid);
        assert(contents(migrated)==bytes && migrated_states==stable_states && migrated_identity==stable_identity);
    }
    write(migrated,valid_v2);
    // Escaped Unicode is accepted, but missing/duplicate/malformed records aren't.
    const auto escaped=mutate(valid_v2,"\xe2\x98\x85","\\u2605");
    write(migrated,escaped);
    assert(Read(migrated,better_english,migrated_states,&migrated_identity)==Result::Loaded && migrated_states==stable_states);
    assert(EnsureV2(migrated,better_english,BuildB,migrated_states,&migrated_identity)==Result::Unchanged);
    const auto wrong_identity=stable_identity;
    assert(EnsureV2(migrated,better_english,"",migrated_states,&migrated_identity)==Result::Invalid);
    assert(migrated_identity==wrong_identity && contents(migrated)==escaped);
    // A blocked migration cannot partially rewrite a valid v1 file.
    write(fresh,R"({"version":1,"overrides":{"000":"2025-01-02T03:04:05Z"}})");
    const auto blocked=contents(fresh);
    assert(EnsureV2(fresh,catalog,BuildB,loaded,&fresh_identity)==Result::Invalid);
    assert(contents(fresh)==blocked);
    assert(fs::remove(migrated));
    assert(fs::remove(migration));
    assert(fs::remove(fresh));
    assert(fs::remove(fresh_dir));

    assert(fs::remove(Path(other)));
    assert(fs::remove(other));
    assert(fs::remove(path));
    assert(fs::remove(genuine));
    assert(fs::remove(directory));
    std::cout<<"Achievement manual overrides: atomic batch, grade reserve, Platinum guard, corruption/lock rejection, journal isolation and stable timestamps passed\n";
}

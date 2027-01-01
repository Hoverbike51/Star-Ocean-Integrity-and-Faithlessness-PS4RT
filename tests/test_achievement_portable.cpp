// SPDX-License-Identifier: GPL-2.0-or-later
#include "../launcher/achievement_portable.h"
#include "../gpu/shim/so5_local_trophies.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <vector>

using namespace So5AchievementPortable;
constexpr std::wstring_view Game=L"CUSA03219";
constexpr std::string_view Early="2022-01-02T03:04:05Z",Later="2024-01-02T03:04:05Z",Latest="2026-01-02T03:04:05Z";
static std::string bytes(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static void write(const fs::path& path,std::string_view text) {
    std::ofstream out(path,std::ios::binary);
    assert(out.write(text.data(),std::streamsize(text.size())));
}
static void set(std::array<char,21>& row,std::string_view stamp) {
    assert(stamp.size()==20);std::memcpy(row.data(),stamp.data(),20);row[20]=0;
}
static void set(char (&row)[21],std::string_view stamp) {
    assert(stamp.size()==20);std::memcpy(row,stamp.data(),20);row[20]=0;
}
static std::string mutate(std::string text,std::string_view from,std::string_view to) {
    auto offset=text.find(from);assert(offset!=std::string::npos);text.replace(offset,from.size(),to);return text;
}
int main() {
    Catalog catalog{};
    for(size_t id=0;id<std::size(So5Achievements::LocalTrophies);++id) {
        const auto& t=So5Achievements::LocalTrophies[id];
        catalog[id]=So5Achievements::Entry{t.grade,t.hidden,t.en,t.en_condition,{}};
    }
    assert(ValidGameCatalog(catalog));
    assert(!ValidGameId(L"CUSA00000")&&!ValidGameId(L"cusa03219"));
    const auto temp=fs::temp_directory_path();
    const auto dir=temp/("so5-achievement-portable-test-"+std::to_string(GetCurrentProcessId())+"-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    const auto title=dir/L"CUSA03219";
    assert(fs::create_directory(title));
    const auto actual=title/L"unlocked.json",grantFile=title/L"granted.json",manualFile=title/L"catalogue.json";
    constexpr std::string_view genuineBytes="{\"unlocked\":{\"002\":\"2024-01-02T03:04:05Z\"}}";
    constexpr std::string_view grantBytes="{\"unlocked\":{\"004\":\"2026-01-02T03:04:05Z\"}}";
    constexpr std::string_view manualBytes="installation-bound catalogue fixture, never edited by portability";
    write(actual,genuineBytes);write(grantFile,grantBytes);write(manualFile,manualBytes);
    Imported imported{};
    assert(ReadImported(title,Game,catalog,imported)==Result::Missing);
    assert(SyncEffective(title,Game,catalog,{},&imported,true)==Result::Unchanged);
    assert(!fs::exists(EffectivePath(title)));
    char genuine[Limit][21]{},granted[Limit][21]{};
    set(genuine[1],Later);set(genuine[2],Early);set(granted[3],Later);set(granted[4],Latest);
    Overrides sourceManual{};
    sourceManual[5].mode=Manual::Mode::Unlocked;set(sourceManual[5].timestamp,Early);
    sourceManual[6].mode=Manual::Mode::Locked;
    Imported sourceImported{};
    set(sourceImported.game[1],Early);set(sourceImported.grants[3],Latest);
    set(sourceImported.grants[7],Early);
    sourceImported.manual[8].mode=Manual::Mode::Unlocked;set(sourceImported.manual[8].timestamp,Later);
    const auto backup=dir/L"player.json";
    assert(Export(backup,Game,catalog,genuine,granted,sourceManual,sourceImported)==Result::Saved);
    const auto backupText=bytes(backup);
    assert(backupText.find("\"gameId\": \"CUSA03219\"")!=std::string::npos);
    assert(backupText.find("installationKey")==std::string::npos&&backupText.find("buildRevision")==std::string::npos);
    assert(backupText.find("catalogue.binding")==std::string::npos&&backupText.find("ownerKey")==std::string::npos);
    assert(Export(backup,Game,catalog,genuine,granted,sourceManual,sourceImported)==Result::Exists);
    assert(bytes(backup)==backupText);
    assert(Export(actual,Game,catalog,genuine,granted,sourceManual,sourceImported)==Result::Invalid);
    assert(Export(dir/L"portable-effective.JSON",Game,catalog,genuine,granted,sourceManual,sourceImported)==Result::Invalid);
    Pack parsed{};
    assert(Parse(backupText,Game,catalog,false,parsed));
    assert(parsed.manual==sourceManual&&parsed.imported==sourceImported);
    assert(std::string_view(parsed.game[1].data())==Later&&std::string_view(parsed.grants[3].data())==Later);
    const auto other=dir/L"CUSA03246";
    assert(Import(backup,other,L"CUSA03246",catalog,{},imported,true)==Result::Invalid);
    assert(!fs::exists(other));
    assert(Import(backup,title,Game,catalog,{},imported,true)==Result::Saved);
    assert(imported.manual[5]==sourceManual[5]&&imported.manual[6]==sourceManual[6]);
    assert(imported.manual[8]==sourceImported.manual[8]&&std::string_view(imported.game[1].data())==Early);
    assert(std::string_view(imported.grants[3].data())==Later);
    const auto first=imported;
    const auto importedBytes=bytes(ImportedPath(title)),cacheBytes=bytes(EffectivePath(title));
    assert(ReadImported(title,Game,catalog,imported)==Result::Loaded&&imported==first);
    assert(Import(backup,title,Game,catalog,{},imported,true)==Result::Unchanged&&imported==first);
    assert(bytes(ImportedPath(title))==importedBytes&&bytes(EffectivePath(title))==cacheBytes);
    assert(bytes(actual)==genuineBytes&&bytes(grantFile)==grantBytes&&bytes(manualFile)==manualBytes);
    char cache[Limit][21]{},display[Limit][21]{};
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED);
    assert(cache[0][0]==0&&std::string_view(cache[1])==Early&&std::string_view(cache[5])==Early);
    assert(cache[6][0]==0&&std::string_view(cache[8])==Later);
    set(display[2],Latest); // existing authentic date must always win
    std::array<Provenance,Limit> provenance{};
    assert(OverlayImported(catalog,imported,{},display,&provenance));
    assert(std::string_view(display[2])==Latest&&provenance[2]==Provenance::None);
    assert(provenance[1]==Provenance::ImportedGame&&provenance[3]==Provenance::ImportedGrant&&
           provenance[5]==Provenance::ImportedManual&&provenance[0]==Provenance::None);
    assert(PortableIds(imported)==L"1,2,3,4,7");
    assert(CombinedManualIds(catalog,imported,{})==L"5,8");

    // Every non-Platinum imported earned claim is insufficient to synthesize 0.
    Pack all{};
    for(size_t id=1;id<=40;++id)set(all.game[id],Early);
    const auto allPath=dir/L"all.json";
    write(allPath,Serialize(Game,catalog,false,all));
    assert(Import(allPath,title,Game,catalog,{},imported,true)==Result::Saved);
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED);
    assert(!cache[0][0]);
    for(size_t id=1;id<=40;++id)assert(cache[id][0]);
    set(all.game[0],Later);write(allPath,Serialize(Game,catalog,false,all));
    assert(Import(allPath,title,Game,catalog,{},imported,true)==Result::Saved);
    std::memset(display,0,sizeof(display));
    assert(OverlayImported(catalog,imported,{},display,&provenance));
    assert(std::string_view(display[0])==Later&&provenance[0]==Provenance::ImportedGame);
    assert(SyncEffective(title,Game,catalog,{},nullptr,false)==Result::Saved);
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED&&!cache[0][0]);
    assert(SyncEffective(title,Game,catalog,{},nullptr,true)==Result::Saved);
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED&&std::string_view(cache[0])==Later);
    assert(SyncEffective(title,Game,catalog,{},nullptr,true)==Result::Unchanged);
    // Reexport never elevates imported rows to genuine even across two hops.
    char empty[Limit][21]{};
    const auto second=dir/L"second.json";
    assert(Export(second,Game,catalog,empty,empty,{},imported)==Result::Saved);
    assert(Parse(bytes(second),Game,catalog,false,parsed));
    assert(parsed.game==Dates{}&&parsed.grants==Dates{}&&parsed.imported==imported);
    assert(bytes(actual)==genuineBytes&&bytes(grantFile)==grantBytes&&bytes(manualFile)==manualBytes);

    // Explicit, conflicting imported manual modes do not silently discard existing edits.
    Pack conflict{};conflict.manual[6].mode=Manual::Mode::Unlocked;set(conflict.manual[6].timestamp,Latest);
    const auto conflicts=dir/L"conflict.json";write(conflicts,Serialize(Game,catalog,false,conflict));
    const auto beforeConflict=imported;
    const auto beforeConflictFile=bytes(ImportedPath(title));
    assert(Import(conflicts,title,Game,catalog,{},imported,true)==Result::Conflict);
    assert(imported==beforeConflict&&bytes(ImportedPath(title))==beforeConflictFile);
    // Independently valid manual layers may not jointly consume a grade reserve.
    std::vector<size_t> bronze;
    for(size_t id=1;id<=40;++id)if(catalog[id]->grade=='B')bronze.push_back(id);
    Overrides local{};
    for(size_t i=0;i<20;++i){local[bronze[i]].mode=Manual::Mode::Unlocked;set(local[bronze[i]].timestamp,Latest);}
    assert(Manual::Validate(catalog,local)==Manual::Result::Loaded);
    Pack over{};over.manual[bronze[20]].mode=Manual::Mode::Unlocked;set(over.manual[bronze[20]].timestamp,Early);
    const auto overPath=dir/L"over.json";write(overPath,Serialize(Game,catalog,false,over));
    assert(Import(overPath,title,Game,catalog,local,imported,true)==Result::Guarded);
    assert(imported==beforeConflict&&bytes(ImportedPath(title))==beforeConflictFile);
    // The local/manual combined guard is also honored by presentation if the
    // player later edits on another screen and stored imported rows conflict.
    Imported conflicting=imported;conflicting.manual=over.manual;
    std::memset(display,0,sizeof(display));
    assert(!OverlayImported(catalog,conflicting,local,display,&provenance));
    assert(provenance[1]==Provenance::ImportedGame); // imported gameplay claims still available

    // Remove all imported provenance of selected IDs without modifying actual journals.
    std::array<unsigned char,Limit> mask{};mask[0]=1;mask[5]=1;
    assert(Remove(title,Game,catalog,{},mask,imported,true)==Result::Saved);
    assert(!imported.game[0][0]&&!imported.grants[0][0]&&imported.manual[5].mode==Manual::Mode::Automatic);
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED&&!cache[0][0]&&!cache[5][0]);
    assert(Remove(title,Game,catalog,{},mask,imported,true)==Result::Unchanged);
    assert(bytes(actual)==genuineBytes&&bytes(grantFile)==grantBytes&&bytes(manualFile)==manualBytes);

    // Strict document/type/title validation. No fallback to a plain journal.
    const auto invalid=dir/L"invalid.json";
    const auto beforeInvalid=imported;const auto beforeInvalidFile=bytes(ImportedPath(title));
    const auto beforeCache=bytes(EffectivePath(title));
    std::vector<std::string> malformed={
        mutate(backupText,"\"version\": 1","\"version\": 2"),
        mutate(backupText,"\"gameId\": \"CUSA03219\"","\"gameId\": \"CUSA03246\""),
        mutate(backupText,"\"001\": \"2024-01-02T03:04:05Z\"","\"001\": \"2024-02-31T03:04:05Z\""),
        mutate(backupText,"\"001\": \"2024-01-02T03:04:05Z\"","\"001\": \"2024-01-02T03:04:05Z\", \"001\": \"2024-01-02T03:04:05Z\""),
        mutate(backupText,"\"001\": \"2024-01-02T03:04:05Z\"","\"041\": \"2024-01-02T03:04:05Z\""),
        mutate(backupText,"\"005\": \"2022-01-02T03:04:05Z\"","\"000\": \"2022-01-02T03:04:05Z\""),
        mutate(backupText,"\"version\": 1","\"version\": 1, \"installationKey\": \"forbidden\""),
        std::string(genuineBytes),std::string(MaxBytes+1,'x')};
    for(const auto& bad:malformed) {
        write(invalid,bad);
        assert(Import(invalid,title,Game,catalog,{},imported,true)==Result::Invalid);
        assert(imported==beforeInvalid&&bytes(ImportedPath(title))==beforeInvalidFile&&bytes(EffectivePath(title))==beforeCache);
    }
    // Explicit old-journal choice accepts only untrusted imported gameplay, never merges into genuine.
    write(invalid,"{\"unlocked\":{\"005\":\"2022-01-02T03:04:05Z\"}}");
    assert(Import(invalid,title,Game,catalog,{},imported,true)==Result::Invalid);
    assert(ImportLegacyJournal(invalid,title,Game,catalog,{},imported,true)==Result::Saved);
    assert(std::string_view(imported.legacy[5].data())==Early&&bytes(actual)==genuineBytes);

    // Authoritative store can survive a blocked cache publish. Caller must not
    // expose cache while SavedNeedsSync; once available, rederive without loss.
    mask={};mask[3]=1;
    HANDLE hold=CreateFileW(EffectivePath(title).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL,nullptr);
    assert(hold!=INVALID_HANDLE_VALUE);
    assert(Remove(title,Game,catalog,{},mask,imported,true)==Result::SavedNeedsSync);
    assert(!imported.game[3][0]&&!imported.grants[3][0]);
    assert(CloseHandle(hold));
    assert(SyncEffective(title,Game,catalog,{},&imported,true)==Result::Saved);
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED&&!cache[3][0]);
    assert(bytes(actual)==genuineBytes&&bytes(grantFile)==grantBytes&&bytes(manualFile)==manualBytes);

    // Malformed authoritative store is not silently replaced or erased.
    const auto validStore=bytes(ImportedPath(title));
    write(ImportedPath(title),"broken");
    const auto lastGood=imported;
    assert(ReadImported(title,Game,catalog,imported)==Result::Invalid&&imported==lastGood);
    assert(SyncEffective(title,Game,catalog,{},&imported,true)==Result::Invalid&&imported==lastGood);
    assert(Import(backup,title,Game,catalog,{},imported,true)==Result::Invalid);
    assert(bytes(ImportedPath(title))=="broken");
    write(ImportedPath(title),validStore);
    // Only the derived cache is disposable; a missing authority cannot retain stale rows.
    assert(fs::remove(ImportedPath(title)));
    assert(SyncEffective(title,Game,catalog,{},&imported,true)==Result::Saved&&imported==Imported{});
    assert(trophy_file_read(EffectivePath(title).c_str(),cache)==TROPHY_FILE_UNCHANGED);
    for(const auto& row:cache)assert(!row[0]);
    assert(bytes(actual)==genuineBytes&&bytes(grantFile)==grantBytes&&bytes(manualFile)==manualBytes);

    // Only this test's newly created directory is cleaned, never real data.
    assert(dir.parent_path()==temp&&dir.filename().wstring().starts_with(L"so5-achievement-portable-test-"));
    std::error_code cleanup;fs::remove_all(dir,cleanup);assert(!cleanup);
    std::cout<<"Portable SO5 progress: exact GAME_ID, provenance/date retention, no Platinum synthesis, strict import, atomic cache recovery, relock and real journal isolation PASS\n";
}

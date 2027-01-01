// SPDX-License-Identifier: GPL-2.0-or-later
// Included by main.cpp inside the launcher's Cockpit namespace.
fs::path achievement_directory() {
    if(!app.game_verified)return {};
    return So5Achievements::Directory(app.root/L"out/CUSA03219/user",app.detected_title_id);
}

constexpr int achievement_card_height=108;
constexpr int achievement_grade_right_offset=355;
constexpr int achievement_bottom_padding=38;
bool achievement_sort_by_grade=false;
constexpr int achievement_first_row=kHeaderHeight+26+222;
constexpr REAL achievement_icon_size=54;
std::future<std::map<int,std::unique_ptr<Bitmap>>> achievement_warmup;
unsigned achievement_catalog_generation=0;
unsigned achievement_journal_revision=0;
unsigned warming_generation=0;
int warming_icon_pixels=0;
fs::file_time_type achievement_catalog_stamp=fs::file_time_type::min();
fs::path achievement_source;
fs::file_time_type achievement_source_stamp=fs::file_time_type::min();
std::wstring achievement_catalog_language;
So5AchievementManual::Overrides achievement_manual{};
So5AchievementPortable::Imported achievement_portable{};
std::array<So5AchievementPortable::Provenance,So5Achievements::Limit> achievement_provenance{};
fs::file_time_type achievement_portable_stamp=fs::file_time_type::min();
So5Achievements::Catalog achievement_english{};
So5AchievementManual::Identity achievement_identity{};
bool achievement_identity_ready=false;
bool achievement_all_natural=false;
std::array<bool,So5Achievements::Limit> achievement_legacy_unverified{};
fs::file_time_type achievement_catalog_mirror_stamp=fs::file_time_type::min();
fs::file_time_type achievement_journal_mirror_stamp=fs::file_time_type::min();
fs::file_time_type achievement_manual_stamp=fs::file_time_type::min();
bool achievement_edit_mode=false;
std::array<bool,So5Achievements::Limit> achievement_selected{};
bool achievement_grade_pack_ready=false;
bool achievement_sound_pack_ready=false;
fs::path achievement_grade_directory;
unsigned achievement_illustration_count=0;
So5GradeAssets::Style trophy_dialog_style=So5GradeAssets::Style::Modern;
std::map<int,std::unique_ptr<Bitmap>> achievement_grade_bitmaps;
int achievement_grade_pixels=0;
struct TrophyWorkResult {
    bool ok{},cancelled{},grade_pack{},sound_pack{},sound_ready{},source_unavailable{};
    uint64_t retry_after_seconds{};
    So5GradeAssets::Style style=So5GradeAssets::Style::Modern;
    size_t metadata_count{};
    std::wstring detail;
};
std::future<TrophyWorkResult> trophy_work;
std::atomic_bool trophy_work_cancel{false};
std::atomic<unsigned> trophy_work_done{0}, trophy_work_total{0};
fs::path trophy_shared_directory() {
    return app.root/L"out/CUSA03219/user/achievements/shared";
}
void update_achievement_assets() {
    const auto shared=trophy_shared_directory();
    achievement_grade_directory=app.trophy_style_selected?
        So5GradeAssets::InstalledFolder(shared,app.trophy_style,false):fs::path{};
    achievement_grade_pack_ready=!achievement_grade_directory.empty();
    achievement_sound_pack_ready=app.trophy_style_selected &&
        !So5GradeAssets::InstalledFolder(shared,app.trophy_style,true).empty();
}
fs::path achievement_trp() {
    return app.game_path.empty()?fs::path{}:fs::path(app.game_path)/L"sce_sys/trophy/trophy00.trp";
}
fs::file_time_type achievement_source_time(const fs::path& path) {
    std::error_code error;
    if(path.empty()) return fs::file_time_type::min();
    return fs::last_write_time(path,error);
}

fs::file_time_type achievement_catalog_time(const fs::path& directory) {
    if (directory.empty()) return fs::file_time_type::min();
    std::error_code error;
    return fs::last_write_time(directory/So5Achievements::CatalogName,error);
}

// PSN/TRP sequence is the canonical default. Grade order affects presentation only.
int achievement_grade_rank(int id) {
    if(!app.trophy_catalog[id])return 4;
    switch(app.trophy_catalog[id]->grade) {
    case 'P':return 0; case 'G':return 1; case 'S':return 2; case 'B':return 3;
    default:return 4;
    }
}
const wchar_t* achievement_sort_locale() {
    const auto& labels=So5Languages::MenuLabels();
    constexpr const wchar_t* locales[]={L"en-US",L"fr-FR",L"es-ES",L"pt-PT",L"pt-BR",L"it-IT",L"de-DE",
        L"ru-RU",L"zh-CN",L"zh-TW",L"ko-KR",L"ja-JP"};
    const auto label=std::find(labels.begin(),labels.end(),app.launcher_language);
    const auto index=size_t(label-labels.begin());
    return index<std::size(locales)?locales[index]:L"en-US";
}
std::vector<int> achievement_order() {
    std::vector<int> ids;
    for(int id=0;id<So5Achievements::Limit;++id)
        if(app.trophy_catalog[id] || app.trophy_unlocks[id][0])ids.push_back(id);
    if(!achievement_sort_by_grade)return ids;
    std::array<std::wstring,So5Achievements::Limit> titles;
    for(int id:ids) {
        const auto& entry=app.trophy_catalog[id];
        titles[id]=entry && entry->hidden && !app.trophy_unlocks[id][0]?
            ps4rt_localize(app.launcher_language,L"Hidden achievement"):
            entry?from_utf8(entry->name.data(),int(entry->name.size())):
            std::wstring(loc(L"Trophée",L"Trophy"))+L" #"+std::to_wstring(id);
    }
    const auto* locale=achievement_sort_locale();
    std::sort(ids.begin(),ids.end(),[&](int a,int b) {
        const int ag=achievement_grade_rank(a),bg=achievement_grade_rank(b);
        if(ag!=bg)return ag<bg;
        int cmp=CompareStringEx(locale,NORM_IGNORECASE,titles[a].c_str(),int(titles[a].size()),
            titles[b].c_str(),int(titles[b].size()),nullptr,nullptr,0);
        if(cmp==0)cmp=CompareStringOrdinal(titles[a].c_str(),int(titles[a].size()),
            titles[b].c_str(),int(titles[b].size()),TRUE);
        return cmp==CSTR_LESS_THAN || ((cmp==0 || cmp==CSTR_EQUAL) && a<b);
    });
    return ids;
}
void set_achievement_sort(bool by_grade) {
    if(achievement_sort_by_grade==by_grade)return;
    achievement_sort_by_grade=by_grade;
    app.scroll[int(Page::Achievements)]=0;
    ++achievement_catalog_generation;
}

void invalidate_achievement_rows(HWND window,const char (&current)[So5Achievements::Limit][21],
                                 TrophyFileResult status) {
    if(achievement_sort_by_grade){InvalidateRect(window,nullptr,FALSE);return;}
    RECT client{};
    GetClientRect(window,&client);
    const int scroll=app.scroll[int(Page::Achievements)];
    const auto invalidate_band=[&](int top,int bottom) {
        const int margin=int(std::floor(42*app.ui_scale))-2;
        RECT dirty{margin,std::max(int(std::floor((kHeaderHeight+1)*app.ui_scale)),int(std::floor(top*app.ui_scale))-2),
                   client.right-margin,std::min(int(std::ceil(app.content_bottom*app.ui_scale)),int(std::ceil(bottom*app.ui_scale))+2)};
        if (dirty.bottom>dirty.top) InvalidateRect(window,&dirty,FALSE);
    };
    bool progress_changed=false;
    int row=achievement_first_row-scroll;
    for (int id=0;id<So5Achievements::Limit;++id) {
        const bool changed=std::memcmp(current[id],app.trophy_unlocks[id],sizeof(current[id]))!=0;
        const bool catalogued=app.trophy_catalog[id].has_value();
        const bool earned=app.trophy_unlocks[id][0]!=0;
        if (!catalogued && (earned!=(current[id][0]!=0))) {
            InvalidateRect(window,nullptr,FALSE);
            return;
        }
        if (!catalogued && !earned) continue;
        if (changed) {
            invalidate_band(row,row+achievement_card_height);
            progress_changed |= earned!=(current[id][0]!=0);
        }
        row+=achievement_card_height;
    }
    if (progress_changed) invalidate_band(kHeaderHeight+26+79-scroll,kHeaderHeight+26+123-scroll);
    if (status!=app.trophy_read_status) invalidate_band(kHeaderHeight+26+127-scroll,kHeaderHeight+26+156-scroll);
}

// Host-local progress preserves provenance; historical plaintext claims are not verified acquisitions.
fs::path achievement_legacy_granted_file(const fs::path& directory) {return directory/L"granted.json";}
fs::path achievement_pending_file(const fs::path& directory) {return directory/L"pending-trophy.json";}
fs::path achievement_journal_file(const fs::path& directory) {return directory/So5Achievements::JournalName;}
bool achievement_archive_legacy(const fs::path& source) {
    auto backup=fs::path(source.wstring()+L".legacy.bak");
    if(trophy_journal_archive(source.c_str(),backup.c_str()))return true;
    // A previous migration backup is never overwritten, even if a stale
    // sidecar is restored with different bytes.
    backup=fs::path(source.wstring()+L".legacy-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".bak");
    return trophy_journal_archive(source.c_str(),backup.c_str())!=0;
}
bool achievement_migrate_pending(const fs::path& directory) {
    const auto old=directory/L"pending-grants.json",dest=achievement_pending_file(directory);
    const auto backup=fs::path(old.wstring()+L".legacy.bak");
    if(trophy_pending_migrate(old.c_str(),dest.c_str(),backup.c_str()))return true;
    const auto alternate=fs::path(old.wstring()+L".legacy-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".bak");
    return trophy_pending_migrate(old.c_str(),dest.c_str(),alternate.c_str())!=0;
}
struct AchievementRepairStamp {
    fs::path directory;
    fs::file_time_type journal{},legacy{},pending{},catalog{};
    bool identityReady=false;
    bool operator==(const AchievementRepairStamp&) const=default;
};
std::optional<AchievementRepairStamp> achievement_last_repair;
AchievementRepairStamp achievement_repair_stamp(const fs::path& directory) {
    return {directory,achievement_source_time(achievement_journal_file(directory)),
        achievement_source_time(achievement_legacy_granted_file(directory)),
        achievement_source_time(directory/L"pending-grants.json"),
        achievement_source_time(So5AchievementManual::Path(directory)),
        achievement_identity_ready};
}
fs::path achievement_journal_cached_path;
fs::file_time_type achievement_journal_cached_stamp=fs::file_time_type::min();
TrophyJournal achievement_journal_cached{};
TrophyFileResult achievement_journal_cached_status=TROPHY_FILE_SKIPPED;
TrophyFileResult achievement_read_journal(const fs::path& path,TrophyJournal& out) {
    const auto stamp=achievement_source_time(path);
    if(path!=achievement_journal_cached_path||stamp!=achievement_journal_cached_stamp||
       achievement_journal_cached_status>=TROPHY_FILE_BUSY) {
        achievement_journal_cached_status=trophy_journal_read(path.c_str(),&achievement_journal_cached,nullptr);
        achievement_journal_cached_path=path;achievement_journal_cached_stamp=stamp;
    }
    out=achievement_journal_cached;return achievement_journal_cached_status;
}
bool achievement_repair_journal(const fs::path& directory) {
    if(app.game_running)return true;
    const auto inputStamp=achievement_repair_stamp(directory);
    if(achievement_last_repair && *achievement_last_repair==inputStamp)return true;
    if(!achievement_migrate_pending(directory))return false;
    const auto path=So5AchievementManual::Path(directory),journalPath=achievement_journal_file(directory);
    TrophyJournal journal{};
    const auto priorStatus=trophy_journal_read(journalPath.c_str(),&journal,nullptr);
    if(priorStatus>=TROPHY_FILE_BUSY)return false;
    const auto oldGrant=achievement_legacy_granted_file(directory);
    char legacy[128][21]{};
    const auto legacyStatus=trophy_file_read(oldGrant.c_str(),legacy);
    if(legacyStatus>=TROPHY_FILE_BUSY)return false;
    const bool migrated=priorStatus!=TROPHY_FILE_SKIPPED||legacyStatus!=TROPHY_FILE_SKIPPED;
    // A genuinely empty/unprepared profile must not create progress files or
    // attempt an exclusive lock in a not-yet-created title directory.
    const auto wrote=!migrated?TROPHY_FILE_UNCHANGED:
        trophy_journal_update(journalPath.c_str(),nullptr,nullptr,
            legacyStatus==TROPHY_FILE_UNCHANGED?legacy:nullptr,nullptr,migrated);
    if(wrote>=TROPHY_FILE_BUSY)return false;
    int protectedFormat=0;
    const auto verified=trophy_journal_read(journalPath.c_str(),&journal,&protectedFormat);
    if(verified>=TROPHY_FILE_BUSY)return false;
    if(legacyStatus!=TROPHY_FILE_SKIPPED) {
        if(!protectedFormat||!journal.legacy_grants_migrated||!achievement_archive_legacy(oldGrant))return false;
    }
    const auto mirrorStamp=achievement_source_time(path),journalStamp=achievement_source_time(journalPath);
    if(achievement_identity_ready && (achievement_catalog_mirror_stamp!=mirrorStamp||achievement_journal_mirror_stamp!=journalStamp)) {
        using MR=So5AchievementManual::Result;
        const auto mirror=So5AchievementManual::SyncProgressMirror(path,achievement_english,journal);
        if(mirror!=MR::Saved&&mirror!=MR::Unchanged)return false;
        achievement_catalog_mirror_stamp=achievement_manual_stamp=achievement_source_time(path);
        achievement_journal_mirror_stamp=journalStamp;
    }
    achievement_last_repair=achievement_repair_stamp(directory);
    achievement_journal_cached_path.clear();
    return true;
}
bool refresh_achievement_journal(HWND window=nullptr) {
    char current[So5Achievements::Limit][21]{};
    TrophyJournal journal{};
    const auto directory=achievement_directory();
    auto status=directory.empty()?TROPHY_FILE_SKIPPED:achievement_read_journal(achievement_journal_file(directory),journal);
    const auto previous_provenance=achievement_provenance;
    const auto previous_legacy=achievement_legacy_unverified;
    const bool previous_natural=achievement_all_natural;
    achievement_provenance.fill(So5AchievementPortable::Provenance::None);
    achievement_legacy_unverified.fill(false);achievement_all_natural=false;
    if(!directory.empty() && app.trophy_has_catalog) {
        const auto manual_path=So5AchievementManual::Path(directory);
        const auto stamp=achievement_source_time(manual_path);
        if(stamp!=achievement_manual_stamp) {
            So5AchievementManual::Overrides read{};So5AchievementManual::Identity identity{};
            const auto outcome=So5AchievementManual::Read(manual_path,achievement_english,read,&identity);
            achievement_manual=read;
            achievement_identity=identity;achievement_identity_ready=outcome==So5AchievementManual::Result::Loaded;
            if(outcome==So5AchievementManual::Result::Invalid)
                app.trophy_notice=loc(L"Catalogue manuel invalide : progression réelle conservée.",L"Invalid manual catalogue: genuine progress retained.");
            achievement_manual_stamp=stamp;
        }
        if(!app.game_running&&status<TROPHY_FILE_BUSY) {
            achievement_repair_journal(directory);
            status=achievement_read_journal(achievement_journal_file(directory),journal);
        }
        if(status<TROPHY_FILE_BUSY) {
            const bool qualified=trophy_journal_qualified(&journal,current,1)!=0;
            achievement_all_natural=trophy_journal_all_natural(&journal)!=0;
            for(int id=0;id<=40;++id)achievement_legacy_unverified[id]=journal.legacy[id][0]&&
                !journal.natural[id][0]&&!journal.authorized[id][0]&&(id!=0||!qualified);
        }
        for(int id=1;id<=40;++id)if(!current[id][0] && achievement_manual[id].mode==So5AchievementManual::Mode::Unlocked)
            std::memcpy(current[id],achievement_manual[id].timestamp.data(),21);
        // Historic display-only lock overrides never suppress a newly earned journal entry.
        if(achievement_identity_ready) {
            const auto imported_stamp=achievement_source_time(So5AchievementPortable::ImportedPath(directory));
            if(imported_stamp!=achievement_portable_stamp) {
                So5AchievementPortable::Imported loaded{};
                const auto r=So5AchievementPortable::ReadImported(directory,app.detected_title_id,achievement_english,loaded);
                achievement_portable=r==So5AchievementPortable::Result::Loaded?loaded:So5AchievementPortable::Imported{};
                achievement_portable_stamp=imported_stamp;
            }
            So5AchievementPortable::OverlayImported(achievement_english,achievement_portable,achievement_manual,current,&achievement_provenance);
        }
    } else if(status<TROPHY_FILE_BUSY) {
        trophy_journal_qualified(&journal,current,1);
        achievement_all_natural=trophy_journal_all_natural(&journal)!=0;
    }
    const bool provenance_changed=previous_provenance!=achievement_provenance||
        previous_legacy!=achievement_legacy_unverified||previous_natural!=achievement_all_natural;
    const bool changed=provenance_changed || status!=app.trophy_read_status || std::memcmp(current,app.trophy_unlocks,sizeof(current))!=0;
    if(provenance_changed && window)InvalidateRect(window,nullptr,FALSE);
    else if (changed && window) invalidate_achievement_rows(window,current,status);
    if (changed) ++achievement_journal_revision;
    app.trophy_read_status=status;
    std::memcpy(app.trophy_unlocks,current,sizeof(current));
    return changed;
}

void clear_achievement_icons() {
    app.trophy_icons.clear();
    achievement_grade_bitmaps.clear();
    achievement_grade_pixels=0;
}

void refresh_achievements() {
    if(app.trophy_work_active) return;
    const auto directory=achievement_directory();
    achievement_source=achievement_trp();
    achievement_source_stamp=achievement_source_time(achievement_source);
    achievement_catalog_language=app.launcher_language;
    const auto catalog_path=So5Achievements::ResolveLocalCatalog(directory,
        app.detected_title_id,std::wstring_view(app.launcher_language));
    const auto catalog=directory.empty()?std::nullopt:So5Achievements::ReadCatalog(catalog_path);
    app.trophy_has_catalog=catalog.has_value();
    app.trophy_catalog=catalog.value_or(So5Achievements::Catalog{});
    // Native local achievement titles remain available without importing artwork.
    // Do not create a manual catalogue from provisional fallback titles.
    if(!app.trophy_has_catalog && !directory.empty() && So5Achievements::SupportedTrophyTitle(app.detected_title_id)) {
        const bool french=app.launcher_language==L"Français";
        for(int id=0;id<41;++id) {
            const auto& t=So5Achievements::LocalTrophies[id];
            app.trophy_catalog[id]=So5Achievements::Entry{t.grade,t.hidden,french?t.fr:t.en,french?t.fr_condition:t.en_condition,{}};
        }
        app.trophy_has_catalog=true;
    }
    app.trophy_directory=directory;
    achievement_portable={};achievement_portable_stamp=fs::file_time_type::min();
    achievement_manual={};achievement_english={};achievement_identity={};achievement_identity_ready=false;
    achievement_manual_stamp=fs::file_time_type::min();achievement_last_repair.reset();achievement_journal_cached_path.clear();achievement_catalog_mirror_stamp=fs::file_time_type::min();achievement_journal_mirror_stamp=fs::file_time_type::min();
    if(catalog.has_value() && !directory.empty()) {
        const auto english=So5Achievements::ReadCatalog(So5Achievements::SelectSharedCatalog(directory,L"English"));
        if(english) {
            bool matching=true;
            for(int id=0;id<41;++id)matching &= (*english)[id] && app.trophy_catalog[id] &&
                (*english)[id]->grade==app.trophy_catalog[id]->grade && (*english)[id]->hidden==app.trophy_catalog[id]->hidden;
            if(matching) {
                achievement_english=*english;
                const auto manual=So5AchievementManual::Path(directory);
                const auto result=So5AchievementManual::EnsureV2(manual,achievement_english,PS4RT_DISPLAY_VERSION_STRING,achievement_manual,&achievement_identity);
                achievement_identity_ready=result==So5AchievementManual::Result::Saved || result==So5AchievementManual::Result::Unchanged;
                if(achievement_identity_ready&&!app.game_running)achievement_repair_journal(directory);
                achievement_manual_stamp=achievement_source_time(manual);
            }
        }
    }
    if(achievement_identity_ready && !directory.empty()) {
        using PR=So5AchievementPortable::Result;
        const auto r=So5AchievementPortable::SyncEffective(directory,app.detected_title_id,achievement_english,achievement_manual,&achievement_portable,true);
        if(r==PR::Saved||r==PR::Unchanged)achievement_portable_stamp=achievement_source_time(So5AchievementPortable::ImportedPath(directory));
    }
    achievement_illustration_count=0;
    if(app.trophy_has_catalog)for(int id=0;id<41;++id) {
        const auto& entry=app.trophy_catalog[id];std::error_code e;
        if(entry && !entry->icon.empty() && fs::is_regular_file(entry->icon,e) && !e)++achievement_illustration_count;
    }
    update_achievement_assets();
    achievement_catalog_stamp=achievement_catalog_time(directory);
    ++achievement_catalog_generation;
    clear_achievement_icons();
    refresh_achievement_journal();
}

void ensure_achievements(HWND window=nullptr) {
    if(app.trophy_work_active) return;
    const auto directory=achievement_directory();
    const auto source=achievement_trp();
    if (directory!=app.trophy_directory || achievement_catalog_time(directory)!=achievement_catalog_stamp ||
        source!=achievement_source || achievement_source_time(source)!=achievement_source_stamp ||
        achievement_catalog_language!=app.launcher_language) {
        refresh_achievements();
        if (window) InvalidateRect(window,nullptr,FALSE);
    } else refresh_achievement_journal(window);
}

void end_achievement_edit() {
    if(!achievement_edit_mode)return;
    achievement_edit_mode=false; achievement_selected.fill(false);
    ++achievement_catalog_generation;
}
void begin_achievement_edit() {
    if(app.busy || app.game_running || !app.trophy_has_catalog || !achievement_identity_ready) return;
    achievement_edit_mode=true;achievement_selected.fill(false);
    app.trophy_notice=loc(L"Édition des succès locaux. Aucune synchronisation PlayStation.",
                           L"Edit local achievements. No PlayStation synchronization.");
    ++achievement_catalog_generation;
}
void toggle_achievement_selection(int id) {
    if(!achievement_edit_mode || app.busy || id<0 || id>=So5Achievements::Limit ||
       !app.trophy_catalog[id] || app.trophy_catalog[id]->grade=='P') return;
    achievement_selected[id]=!achievement_selected[id];
}
void change_achievement_selection(So5AchievementManual::Mode mode) {
    if(!achievement_edit_mode || app.game_running || app.busy || !achievement_identity_ready) return;
    std::vector<So5AchievementManual::Change> changes;unsigned char removal[128]{};
    for(int id=1;id<=40;++id)if(achievement_selected[id]) {
        changes.push_back({id,mode==So5AchievementManual::Mode::Locked?So5AchievementManual::Mode::Automatic:mode});
        if(mode==So5AchievementManual::Mode::Locked){removal[id]=1;removal[0]=1;}
    }
    if(changes.empty())return;
    const auto directory=achievement_directory();if(directory.empty()) return;
    const auto path=So5AchievementManual::Path(directory);
    if(mode==So5AchievementManual::Mode::Unlocked) {
        auto planned=achievement_manual;So5AchievementManual::Overrides combined{};
        std::array<char,21> now{};if(!So5AchievementManual::TimestampNow(now))return;
        for(const auto& change:changes){planned[change.id].mode=change.mode;planned[change.id].timestamp=now;}
        if(!So5AchievementPortable::EffectiveManual(achievement_english,achievement_portable,planned,combined)) {
            app.trophy_notice=loc(L"Refus : Platine protégé. Réserve obligatoire : 2 bronze + 1 argent.",L"Denied: Platinum protected. Keep 2 bronze + 1 silver outside manual unlocks.");return;
        }
    }
    // Remove selected local provenance only after explicit lock. No save-game editing.
    const auto result=So5AchievementManual::Apply(path,achievement_english,changes,achievement_manual,PS4RT_DISPLAY_VERSION_STRING,&achievement_identity);
    using Result=So5AchievementManual::Result;
    if(result==Result::Saved || result==Result::Unchanged) {
        achievement_manual_stamp=achievement_source_time(path);
        achievement_selected.fill(false);
        bool reset=true;
        if(mode==So5AchievementManual::Mode::Locked) {
            const auto j=trophy_journal_update(achievement_journal_file(directory).c_str(),nullptr,nullptr,nullptr,removal,0);
            const auto q=trophy_file_remove(achievement_pending_file(directory).c_str(),removal);
            const auto pr=So5AchievementPortable::Remove(directory,app.detected_title_id,achievement_english,achievement_manual,removal,achievement_portable,true);
            using PR=So5AchievementPortable::Result;
            reset=j<TROPHY_FILE_BUSY && q<TROPHY_FILE_BUSY && (pr==PR::Saved||pr==PR::Unchanged);
            achievement_portable_stamp=achievement_source_time(So5AchievementPortable::ImportedPath(directory));
        }
        app.trophy_notice=reset?loc(L"Modification locale enregistrée.",L"Local change saved."):
            loc(L"Réinitialisation incomplète : réessaie lorsque les journaux sont disponibles.",L"Reset incomplete: retry when journals are available.");
        refresh_achievement_journal();++achievement_journal_revision;
    } else if(result==Result::Guarded) {
        app.trophy_notice=loc(L"Refus : Platine protégé. Réserve obligatoire : 2 bronze + 1 argent.",
                               L"Denied: Platinum protected. Keep 2 bronze + 1 silver outside manual unlocks.");
    } else app.trophy_notice=loc(L"Édition annulée : catalogue indisponible ou invalide.",L"Edit aborted: catalogue unavailable or invalid.");
}
AchievementLaunchState achievement_launch_state() {
    ensure_achievements();AchievementLaunchState state;
    const auto directory=achievement_directory();
    if(directory.empty() || !app.trophy_has_catalog)return state;
    if(std::all_of(app.trophy_catalog.begin(),app.trophy_catalog.begin()+41,[](const auto& x){return x.has_value();}))state.count=L"41";
    if(achievement_identity_ready) {
        using PR=So5AchievementPortable::Result;
        const auto sync=So5AchievementPortable::SyncEffective(directory,app.detected_title_id,achievement_english,achievement_manual,&achievement_portable,true);
        const bool synced=sync==PR::Saved||sync==PR::Unchanged;
        if(synced)state.portable_file=So5AchievementPortable::EffectivePath(directory).wstring();
        state.manual_ids=So5AchievementPortable::CombinedManualIds(achievement_english,synced?achievement_portable:So5AchievementPortable::Imported{},achievement_manual);
    }
    const auto shared=trophy_shared_directory();
    if(achievement_repair_journal(directory))state.pending_file=achievement_pending_file(directory).wstring();
    if(app.trophy_style_selected) {
        state.grade_dir=So5GradeAssets::InstalledFolder(shared,app.trophy_style,false).wstring();
        state.sound_dir=So5GradeAssets::InstalledFolder(shared,app.trophy_style,true).wstring();
    }
    state.grade_style=(!state.grade_dir.empty()||!state.sound_dir.empty())?
        (app.trophy_style==So5GradeAssets::Style::Legacy?L"legacy":L"modern"):L"generic";
    return state;
}

void achievement_fit_text(Graphics&,const std::wstring&,REAL,REAL,REAL,REAL,REAL,Color,FontStyle,bool,bool);
void trophy_action_button(Graphics& g,int id,const std::wstring& label,REAL x,REAL y,REAL width,REAL height,bool selected,bool enabled) {
    const bool hot=enabled && app.hover==id;
    SolidBrush fill(!enabled?Color(115,45,52,61):selected?Color(255,82,207,244):hot?Color(220,49,75,94):Color(185,30,48,61));
    rounded(g,RectF(x,y,width,height),10,fill);
    achievement_fit_text(g,label,x+5,y+2,width-10,height-4,14,selected&&enabled?Color(255,2,21,31):Color(255,235,242,247),FontStyleBold,false,true);
    if(enabled)hit(id,x,y,width,height);
}
void draw_trophy_preparation(Graphics& g,REAL x,REAL top,REAL width) {
    card(g,x,top,width,198);
    const auto accent=Color(255,82,207,244);
    text(g,loc(L"PRÉPARER LES TROPHÉES",L"PREPARE TROPHIES"),x+18,top+12,width-36,24,10,
         Color(255,113,147,165),FontStyleBold);
    const std::wstring states=std::wstring(loc(L"Illustrations : ",L"Artwork: "))+std::to_wstring(achievement_illustration_count)+L"/41  ·  "+
        loc(L"Icônes : ",L"Icons: ")+(achievement_grade_pack_ready?L"5/5":loc(L"Génériques",L"Generic"))+L"  ·  "+
        loc(L"SFX : ",L"SFX: ")+(achievement_sound_pack_ready?loc(L"Installés",L"Installed"):loc(L"Génériques",L"Generic"));
    const std::wstring notice=app.trophy_prepare_notice.empty()?
        (achievement_illustration_count==41?loc(L"Illustrations importées.",L"Artwork imported."):
         loc(L"Choisis un .trp pour importer les illustrations.",L"Select a .trp to import artwork.")):app.trophy_prepare_notice;
    achievement_fit_text(g,states,x+18,top+36,width-36,19,12,Color(255,226,238,244),FontStyleBold,false,false);
    achievement_fit_text(g,notice,x+18,top+54,width-36,18,11,Color(255,155,183,199),FontStyleRegular,false,false);
    const REAL w=(width-48)/2;
    trophy_action_button(g,HitTrophyAssetsFolder,loc(L"Dossier des icônes",L"Icon folder"),x+18,top+73,w,39,false,!app.trophy_work_active);
    trophy_action_button(g,HitTrophyPrepare,loc(L"Sélectionner un .trp",L"Select a .trp"),x+30+w,top+73,w,39,false,
           !app.busy && app.game_verified && !app.pkg_selected);
    const REAL part=(width-60)/3;
    const bool pack_selected=app.trophy_style_selected;
    trophy_action_button(g,HitTrophyModern,loc(L"Trophées modernes",L"Modern trophies"),x+18,top+119,part,36,
           pack_selected && app.trophy_style==So5GradeAssets::Style::Modern,!app.busy);
    trophy_action_button(g,HitTrophyLegacy,loc(L"Trophées Legacy",L"Legacy trophies"),x+24+part,top+119,part,36,
           pack_selected && app.trophy_style==So5GradeAssets::Style::Legacy,!app.busy);
    trophy_action_button(g,HitTrophyGeneric,loc(L"Générique",L"Generic"),x+30+2*part,top+119,part,36,
           !pack_selected,!app.busy);
    const auto total=trophy_work_total.load(), done=trophy_work_done.load();
    const bool action=app.trophy_work_active || app.trophy_pack_failed;
    const auto* label=app.trophy_work_active?loc(L"Annuler",L"Cancel"):loc(L"Lien de secours",L"Fallback link");
    const REAL action_width=action?std::min<REAL>(width/2-24,std::max<REAL>(126,label_width(g,label,15,FontStyleBold)+20)):0;
    const REAL bar_width=width-36-(action?action_width+10:0);
    if(total) {
        SolidBrush track(Color(190,25,48,62)), fill(accent);
        rounded(g,RectF(x+18,top+164,bar_width,8),4,track);
        if(done)rounded(g,RectF(x+18,top+164,bar_width*std::min(done,total)/total,8),4,fill);
        text(g,std::to_wstring(std::min(done,total)*100/total)+L" %",x+18,top+172,bar_width,20,10,accent);
    }
    if(action)
        button(g,app.trophy_work_active?HitTrophyCancel:HitTrophyFallback,label,
               x+width-18-action_width,top+160,action_width,32,false,
               !app.trophy_work_active || !trophy_work_cancel);
}
void show_trophy_icon_fallback(bool open_page);
void show_trophy_sound_fallback();
void poll_trophy_work(HWND window) {
    if(!app.trophy_work_active)return;
    if(!trophy_work.valid() || trophy_work.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) {
        InvalidateRect(window,nullptr,FALSE);return;
    }
    TrophyWorkResult result;
    try{result=trophy_work.get();}catch(...){result.detail=L"Operation failed";}
    app.trophy_work_active=false;app.busy=false;KillTimer(window,9);
    app.trophy_pack_failed=result.grade_pack&&!result.ok&&!result.cancelled;
    if(result.grade_pack) {
        if(result.ok) {
            app.trophy_style=result.style;
            save_settings();
            app.trophy_prepare_notice=result.sound_ready?loc(L"Pack prêt · icônes + sons",L"Pack ready · icons + sounds"):
                loc(L"Icônes prêtes · SFX à installer séparément",L"Icons ready · SFX installed separately");
        } else if(result.cancelled)app.trophy_prepare_notice=loc(L"Téléchargement annulé.",L"Download canceled.");
        else {
            app.trophy_failed_style=result.style;
            app.trophy_prepare_notice=result.retry_after_seconds?
                std::wstring(loc(L"Attente avant nouveau téléchargement : ",L"Download cooldown: "))+
                std::to_wstring((result.retry_after_seconds+59)/60)+L" min":
                loc(L"Source indisponible. Lien de secours ou dossier manuel.",L"Source unavailable. Use fallback link or manual folder.");
            append_log(L"Trophy icons: "+result.detail);
            if(result.source_unavailable && !result.retry_after_seconds)show_trophy_icon_fallback(true);
        }
    } else if(result.sound_pack) {
        if(result.ok)app.trophy_prepare_notice=loc(L"SFX vérifiés et installés.",L"Verified SFX installed.");
        else if(result.cancelled)app.trophy_prepare_notice=loc(L"Téléchargement annulé.",L"Download canceled.");
        else {
            app.trophy_prepare_notice=result.retry_after_seconds?
                std::wstring(loc(L"Attente avant nouveau téléchargement : ",L"Download cooldown: "))+
                std::to_wstring((result.retry_after_seconds+59)/60)+L" min":
                loc(L"Source SFX indisponible. Import ZIP possible.",L"SFX source unavailable. ZIP import is available.");
            append_log(L"Trophy SFX: "+result.detail);
            show_trophy_sound_fallback();
        }
    } else if(result.ok) {
        app.trophy_prepare_notice=loc(L"41 illustrations prêtes · métadonnées officielles : ",L"41 images ready · official metadata: ")+std::to_wstring(result.metadata_count);
        if(result.cancelled)app.trophy_prepare_notice+=loc(L" (interrompu)",L" (canceled)");
    } else app.trophy_prepare_notice=result.cancelled?
        loc(L"Préparation annulée.",L"Preparation canceled."):
        loc(L"TRP non compatible avec le jeu sélectionné.",L"TRP does not match the selected game.");
    refresh_achievements();
    InvalidateRect(window,nullptr,FALSE);
}
void choose_trophy_trp() {
    if(app.busy || !app.game_verified || app.pkg_selected)return;
    const auto selected=pick_path(false,loc(L"Choisir le pack de trophées du jeu (.trp)",L"Choose the game's trophy pack (.trp)"),false,true);
    if(selected.empty())return;
    const auto installed=achievement_trp(), directory=achievement_directory(), shared=trophy_shared_directory();
    const auto title=app.detected_title_id;
    app.trophy_work_active=true;app.busy=true;app.trophy_pack_failed=false;trophy_work_cancel=false;
    trophy_work_done=0;trophy_work_total=52;
    app.trophy_prepare_notice=loc(L"Vérification et préparation du TRP...",L"Checking and preparing the TRP...");
    try {
        trophy_work=std::async(std::launch::async,[selected,installed,directory,shared,title] {
            TrophyWorkResult r;
            if(!So5Achievements::SameGameTrp(fs::path(selected),installed))return r;
            const auto progress=[](unsigned done,unsigned total) {
                trophy_work_done=done;trophy_work_total=total+11;return !trophy_work_cancel.load();
            };
            r.ok=So5Achievements::PrepareSharedCatalog(directory,selected,title,progress);
            if(!r.ok){r.cancelled=trophy_work_cancel;return r;}
            if(!trophy_work_cancel) {
                const auto meta=So5Achievements::ImportOfficialMetadata(shared,[](size_t done,size_t total){
                    trophy_work_done=41+unsigned(done);trophy_work_total=41+unsigned(total);return !trophy_work_cancel.load();
                });
                r.metadata_count=meta.imported+meta.cached;
            }
            if(!trophy_work_cancel)trophy_work_done=trophy_work_total.load();
            r.cancelled=trophy_work_cancel;
            return r;
        });
        SetTimer(app.window,9,50,nullptr);
    } catch(...) {app.trophy_work_active=false;app.busy=false;}
}
void choose_trophy_generic_style() {
    if(app.busy)return;
    app.trophy_style_selected=false;
    app.trophy_pack_failed=false;
    update_achievement_assets();
    trophy_work_done=0;trophy_work_total=0;
    clear_achievement_icons();
    ++achievement_catalog_generation;
    save_settings();
    app.trophy_prepare_notice=loc(L"Icônes de trophées génériques sélectionnées.",L"Generic trophy icons selected.");
}
void select_trophy_style(So5GradeAssets::Style style) {
    app.trophy_style=style;app.trophy_style_selected=true;app.trophy_pack_failed=false;
    update_achievement_assets();
    clear_achievement_icons();++achievement_catalog_generation;save_settings();
}
void choose_trophy_grade_style(So5GradeAssets::Style style) {
    if(app.busy)return;
    trophy_dialog_style=style;select_trophy_style(style);
    trophy_work_done=0;trophy_work_total=0;app.trophy_prepare_notice.clear();
    const auto name=style==So5GradeAssets::Style::Legacy?loc(L"Trophées Legacy",L"Legacy trophies"):loc(L"Trophées modernes",L"Modern trophies");
    const std::wstring body=std::wstring(loc(L"Icônes : ",L"Icons: "))+(achievement_grade_pack_ready?L"5/5":loc(L"Non installées",L"Not installed"))+L"\n"+
        loc(L"SFX : ",L"SFX: ")+(achievement_sound_pack_ready?loc(L"Installés",L"Installed"):loc(L"Génériques",L"Generic"))+L"\n\n"+
        loc(L"Installation indépendante. Les ZIP vérifiés sont conservés pour une restauration hors ligne.",L"Install separately. Verified ZIPs are retained for offline recovery.");
    show_modal(name,body,loc(L"Installer icônes",L"Install icons"),loc(L"Fermer",L"Close"),ModalAction::TrophyPackOptions,loc(L"Installer SFX",L"Install SFX"));
}
void install_trophy_icons(So5GradeAssets::Style style,bool mirrors=false,const fs::path& archive={}) {
    if(app.busy)return;
    trophy_dialog_style=style;select_trophy_style(style);
    const auto shared=trophy_shared_directory();
    app.trophy_work_active=true;app.busy=true;app.trophy_pack_failed=false;trophy_work_cancel=false;
    trophy_work_done=0;trophy_work_total=5;
    app.trophy_prepare_notice=loc(L"Préparation des cinq icônes de trophée...",L"Preparing five trophy icons...");
    try {
        trophy_work=std::async(std::launch::async,[shared,style,mirrors,archive] {
            TrophyWorkResult r;r.grade_pack=true;r.style=style;
            const bool exempt=So5DevExemption::IsAuthorized(shared/L"HMV.token ID",std::span<const unsigned char>(kSo5GrantOwnerPublicKey));
            const auto progress=[](unsigned done,unsigned total){trophy_work_done=done;trophy_work_total=total;return !trophy_work_cancel.load();};
            const auto downloaded=!archive.empty()?So5GradeAssets::ImportIconArchive(shared,style,archive,progress):
                mirrors?So5GradeAssets::DownloadPngMirrorPack(shared,style,progress,exempt):So5GradeAssets::DownloadPack(shared,style,progress,exempt);
            r.ok=downloaded.ok;r.cancelled=downloaded.cancelled;r.detail=downloaded.detail;r.retry_after_seconds=downloaded.retry_after_seconds;
            r.source_unavailable=!mirrors && archive.empty() && downloaded.source_unavailable;
            r.sound_ready=So5GradeAssets::SoundReady(shared,style);
            if(r.ok)trophy_work_done=trophy_work_total.load();
            return r;
        });
        SetTimer(app.window,9,50,nullptr);
    } catch(...) {app.trophy_work_active=false;app.busy=false;}
}
void show_trophy_sound_fallback() {
    show_modal(loc(L"Archive SFX",L"SFX archive"),
        loc(L"Sélectionne un ZIP WAV local autorisé. Il sera vérifié, conservé dans Archives et extrait dans le pack choisi.",L"Select an authorized local WAV ZIP. It will be verified, retained in Archives and extracted into the selected pack."),
        loc(L"Importer ZIP",L"Import ZIP"),loc(L"Fermer",L"Close"),ModalAction::TrophySoundOptions,loc(L"Page source",L"Source page"));
}
void install_trophy_sounds() {
    if(app.busy)return;
    const auto style=trophy_dialog_style;const auto shared=trophy_shared_directory();
    select_trophy_style(style);
    app.trophy_work_active=true;app.busy=true;app.trophy_pack_failed=false;trophy_work_cancel=false;
    trophy_work_done=0;trophy_work_total=2;
    app.trophy_prepare_notice=loc(L"Préparation des SFX de trophée...",L"Preparing trophy SFX...");
    try {
        trophy_work=std::async(std::launch::async,[shared,style] {
            TrophyWorkResult r;r.sound_pack=true;r.style=style;
            const bool exempt=So5DevExemption::IsAuthorized(shared/L"HMV.token ID",std::span<const unsigned char>(kSo5GrantOwnerPublicKey));
            const auto progress=[](unsigned done,unsigned total){trophy_work_done=done;trophy_work_total=total;return !trophy_work_cancel.load();};
            const auto result=So5GradeAssets::DownloadSoundPack(shared,style,progress,exempt);
            r.ok=result.ok;r.cancelled=result.cancelled;r.detail=result.detail;r.retry_after_seconds=result.retry_after_seconds;
            if(r.ok)trophy_work_done=trophy_work_total.load();
            return r;
        });
        SetTimer(app.window,9,50,nullptr);
    } catch(...) {app.trophy_work_active=false;app.busy=false;show_trophy_sound_fallback();}
}
void import_trophy_sound_zip() {
    if(app.busy)return;
    const auto style=trophy_dialog_style;
    const auto path=pick_path(false,loc(L"Sélectionner une archive SFX ZIP",L"Select an SFX ZIP archive"),false,false,true);
    if(path.empty())return;
    const auto result=So5GradeAssets::ImportSoundArchive(trophy_shared_directory(),style,path);
    update_achievement_assets();
    app.trophy_prepare_notice=result.ok?loc(L"SFX vérifiés et installés.",L"Verified SFX installed."):
        loc(L"Archive SFX invalide ou incompatible.",L"Invalid or incompatible SFX archive.");
    if(!result.ok)append_log(L"Trophy SFX: "+result.detail);
}
void open_trophy_sound_source() {
    const auto* page=So5GradeAssets::FallbackUrl(trophy_dialog_style,true);
    ShellExecuteW(app.window,L"open",page,nullptr,nullptr,SW_SHOWNORMAL);
    app.trophy_prepare_notice=loc(L"Importe ensuite ton ZIP local depuis SFX.",L"Then import your local ZIP from SFX.");
}
void open_trophy_grade_folder() {
    const auto folder=trophy_shared_directory()/L"PS_Trophy";
    std::error_code ec;fs::create_directories(folder,ec);
    if(!ec)open_path(folder);
}
void show_trophy_icon_fallback(bool open_page) {
    trophy_dialog_style=app.trophy_failed_style;
    if(open_page)ShellExecuteW(app.window,L"open",So5GradeAssets::FallbackUrl(trophy_dialog_style),nullptr,nullptr,SW_SHOWNORMAL);
    show_modal(loc(L"Archives vérifiées",L"Verified archives"),
        loc(L"Importe l'archive ZIP originale. Le secours PNG reste disponible. Seuls les fichiers dont le SHA-256 correspond sont acceptés.",L"Import the original ZIP archive. The PNG mirror remains available. Only files matching the SHA-256 are accepted."),
        loc(L"Importer ZIP",L"Import ZIP"),loc(L"Fermer",L"Close"),ModalAction::TrophyIconFallback,loc(L"Miroirs PNG",L"PNG mirrors"));
}
void open_trophy_fallback(){show_trophy_icon_fallback(true);}
void import_trophy_icon_zip() {
    if(app.busy)return;
    const auto style=trophy_dialog_style;
    const auto path=pick_path(false,loc(L"Sélectionner une archive d'icônes ZIP",L"Select an icon ZIP archive"),false,false,true);
    if(!path.empty())install_trophy_icons(style,false,path);
}

void import_achievement_journal() {
    if(app.busy || app.game_running || achievement_edit_mode || !achievement_identity_ready)return;
    const auto directory=achievement_directory();if(directory.empty())return;
    const std::wstring title=std::wstring(loc(L"Importer une sauvegarde de succès pour ",L"Import achievement backup for "))+app.detected_title_id;
    const auto path=pick_path(false,title.c_str(),true);
    if(path.empty() || directory!=achievement_directory())return;
    using PR=So5AchievementPortable::Result;
    auto result=So5AchievementPortable::Import(path,directory,app.detected_title_id,achievement_english,achievement_manual,achievement_portable,true);
    // Explicit selection of an old unlocked.json imports into the displayed backup layer only.
    if(result==PR::Invalid && fs::path(path).filename()==So5Achievements::JournalName)
        result=So5AchievementPortable::ImportLegacyJournal(path,directory,app.detected_title_id,achievement_english,achievement_manual,achievement_portable,true);
    app.trophy_notice=result==PR::Saved?loc(L"Progression importée. Les succès locaux sont conservés.",L"Progress imported. Local achievements retained."):
        result==PR::Unchanged?loc(L"Aucun nouveau succès dans cette sauvegarde.",L"No new achievements in this backup."):
        result==PR::SavedNeedsSync?loc(L"Import enregistré. Actualise pour terminer la synchronisation.",L"Import saved. Refresh to complete synchronization."):
        loc(L"Sauvegarde incompatible ou import refusé. Progression locale intacte.",L"Incompatible backup or import denied. Local progress intact.");
    achievement_portable_stamp=achievement_source_time(So5AchievementPortable::ImportedPath(directory));
    refresh_achievement_journal();++achievement_catalog_generation;
}
void export_achievement_progress() {
    if(app.busy || app.game_running || achievement_edit_mode || !achievement_identity_ready)return;
    const auto directory=achievement_directory();if(directory.empty())return;
    const auto path=pick_achievement_export_path();if(path.empty() || directory!=achievement_directory())return;
    TrophyJournal journal{};
    using PR=So5AchievementPortable::Result;
    if(trophy_journal_read(achievement_journal_file(directory).c_str(),&journal,nullptr)>=TROPHY_FILE_BUSY)return;
    So5AchievementPortable::Imported imported{};
    const auto read=So5AchievementPortable::ReadImported(directory,app.detected_title_id,achievement_english,imported);
    const auto result=(read==PR::Loaded||read==PR::Missing)?So5AchievementPortable::Export(path,app.detected_title_id,achievement_english,journal.natural,journal.authorized,achievement_manual,imported,journal.legacy):read;
    app.trophy_notice=result==PR::Saved?loc(L"Sauvegarde des succès exportée.",L"Achievement backup exported."):
        result==PR::Exists?loc(L"Fichier déjà présent. Choisis un nouveau nom.",L"File already exists. Choose a new name."):
        loc(L"Export impossible. Progression locale intacte.",L"Export failed. Local progress intact.");
}

int achievements_content_height() {
    int rows=0;
    for(int id=0;id<So5Achievements::Limit;++id)
        if(app.trophy_catalog[id] || app.trophy_unlocks[id][0])++rows;
    return 222+rows*achievement_card_height+achievement_bottom_padding;
}

std::unique_ptr<Bitmap> load_achievement_icon(const fs::path& path,int pixels) {
    std::error_code error;
    const auto size=fs::file_size(path,error);
    if (error || size==0 || size>1024*1024) return {};
    std::unique_ptr<Image> image(Image::FromFile(path.c_str()));
    if (!image || image->GetLastStatus()!=Ok || !image->GetWidth() || !image->GetHeight() ||
        image->GetWidth()>512 || image->GetHeight()>512) return {};
    return rasterize_artwork(image.get(),pixels,pixels,false);
}

void set_achievement_icon_size(REAL scale) {
    const int pixels=int(std::ceil(achievement_icon_size*scale));
    if (app.trophy_icon_pixels==pixels) return;
    clear_achievement_icons();
    app.trophy_icon_pixels=pixels;
}

void finish_achievement_warmup() {
    if (!achievement_warmup.valid()) return;
    try {
        auto images=achievement_warmup.get();
        if (warming_generation==achievement_catalog_generation && warming_icon_pixels==app.trophy_icon_pixels)
            app.trophy_icons.merge(images);
    } catch (const std::exception&) {
        // Drawing can still load any visible thumbnails on demand.
    }
}

void start_achievement_warmup(REAL scale,int height) {
    if (achievement_warmup.valid()) {
        if (achievement_warmup.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) return;
        finish_achievement_warmup();
    }
    set_achievement_icon_size(scale);
    const int scroll=std::clamp(app.scroll[int(Page::Achievements)],0,
                               std::max(0,achievements_content_height()-(height-kHeaderHeight-28)));
    int row=achievement_first_row-scroll;
    std::vector<std::pair<int,fs::path>> files;
    for (const int id:achievement_order()) {
        if(row>=height-32)break;
        const auto& entry=app.trophy_catalog[id];
        const bool earned=app.trophy_unlocks[id][0]!=0;
        if (!entry && !earned) continue;
        if (row+achievement_card_height>kHeaderHeight && entry && (!entry->hidden || earned) &&
            !app.trophy_icons.contains(id)) files.emplace_back(id,entry->icon);
        row+=achievement_card_height;
    }
    if (files.empty()) return;
    warming_generation=achievement_catalog_generation;
    warming_icon_pixels=app.trophy_icon_pixels;
    try {
        achievement_warmup=std::async(std::launch::async,[files=std::move(files),pixels=warming_icon_pixels] {
            std::map<int,std::unique_ptr<Bitmap>> images;
            for (const auto& [id,path]:files) images.emplace(id,load_achievement_icon(path,pixels));
            return images;
        });
    } catch (const std::system_error&) {
        // The normal paint path remains available if a worker cannot start.
    }
}

Bitmap* achievement_icon(int id,const fs::path& path) {
    auto [slot,inserted]=app.trophy_icons.try_emplace(id);
    if (inserted) slot->second=load_achievement_icon(path,app.trophy_icon_pixels);
    return slot->second.get();
}

// Separate grade and hidden-state pictograms. Game artwork comes from the user's TRP.
Color achievement_grade_color(char grade,bool hidden) {
    if(hidden) return Color(255,0,0,0);
    switch(grade) {
    case 'P': return Color(255,161,219,241);
    case 'G': return Color(255,235,185,69);
    case 'S': return Color(255,192,204,217);
    default: return Color(255,183,120,76);
    }
}
Bitmap* achievement_grade_bitmap(char grade,bool hidden) {
    const auto* name=So5GradeAssets::IconName(grade,hidden);
    if(!achievement_grade_pack_ready||!name)return nullptr;
    const int pixels=std::max(1,int(std::ceil(50*app.ui_scale)));
    if(achievement_grade_pixels!=pixels){achievement_grade_bitmaps.clear();achievement_grade_pixels=pixels;}
    const int key=hidden?'H':grade;
    auto [slot,inserted]=achievement_grade_bitmaps.try_emplace(key);
    if(inserted) {
        const auto path=achievement_grade_directory/name;
        std::error_code e;const auto size=fs::file_size(path,e);
        if(!e && size && size<=8*1024*1024) {
            std::unique_ptr<Image> image(Image::FromFile(path.c_str()));
            if(image && image->GetLastStatus()==Ok && image->GetWidth() && image->GetHeight() &&
               image->GetWidth()<=2048 && image->GetHeight()<=2048)
                slot->second=rasterize_artwork(image.get(),pixels,pixels,false);
        }
    }
    return slot->second.get();
}
void draw_achievement_grade(Graphics& g,REAL x,REAL y,char grade,bool hidden) {
    if(auto* bitmap=achievement_grade_bitmap(grade,hidden)) {
        // Black hidden grade remains readable against a neutral contrasting tile.
        SolidBrush plate(hidden?Color(205,130,148,159):Color(125,18,40,55));
        rounded(g,RectF(x-5,y-3,54,56),9,plate);
        draw_rasterized_artwork(g,bitmap,x-3,y,achievement_grade_pixels,achievement_grade_pixels);return;
    }
    SolidBrush base(Color(255,54,78,94)), fill(achievement_grade_color(grade,hidden));
    rounded(g,RectF(x,y,34,40),6,base);
    Pen outline(achievement_grade_color(grade,hidden),2.2f);
    g.DrawArc(&outline,x+4,y+6,10.f,16.f,75.f,210.f);
    g.DrawArc(&outline,x+20,y+6,10.f,16.f,-105.f,210.f);
    const PointF cup[]={{x+9,y+5},{x+25,y+5},{x+23,y+18},{x+19,y+23},{x+19,y+30},
                       {x+25,y+32},{x+25,y+35},{x+9,y+35},{x+9,y+32},{x+15,y+30},
                       {x+15,y+23},{x+11,y+18}};
    g.FillPolygon(&fill,cup,int(std::size(cup)));
}
void draw_achievement_lock(Graphics& g,REAL x,REAL y) {
    SolidBrush tile(Color(255,31,53,70)), metal(Color(255,155,183,199)), key(Color(255,31,53,70));
    rounded(g,RectF(x,y,54,54),8,tile);
    Pen arc(Color(255,155,183,199),4);
    g.DrawArc(&arc,x+17,y+8,20.f,27.f,180.f,180.f);
    rounded(g,RectF(x+13,y+23,28,23),4,metal);
    g.FillEllipse(&key,x+24,y+29,6.f,6.f);
    g.FillRectangle(&key,x+26,y+34,2.f,6.f);
}
void draw_locked_achievement_art(Graphics& g,Bitmap* icon,REAL x,REAL y) {
    // De-saturate while preparing the retained frame; tab clicks blit the cached pixels.
    ImageAttributes attrs;
    ColorMatrix gray={{{.299f,.299f,.299f,0,0},{.587f,.587f,.587f,0,0},
                      {.114f,.114f,.114f,0,0},{0,0,0,1,0},{0,0,0,0,1}}};
    attrs.SetColorMatrix(&gray,ColorMatrixFlagsDefault,ColorAdjustTypeBitmap);
    const int pixels=app.trophy_icon_pixels;
    PointF origin(x,y);g.TransformPoints(CoordinateSpaceDevice,CoordinateSpaceWorld,&origin,1);
    const auto state=g.Save();g.ResetTransform();
    g.DrawImage(icon,Rect(int(std::round(origin.X)),int(std::round(origin.Y)),pixels,pixels),
                0,0,pixels,pixels,UnitPixel,&attrs);
    g.Restore(state);
}
// Fit each translated label inside its own rectangle. Only the trophy row
// text uses this helper: no change to other pages or cached-font defaults.
void achievement_fit_text(Graphics& g,const std::wstring& value,REAL x,REAL y,REAL width,REAL height,
                          REAL size,Color color,FontStyle style=FontStyleRegular,bool wrap=false,bool center=false) {
    if(value.empty() || width<=0 || height<=0 || !g.IsVisible(RectF(x,y,width,height)))return;
    const RectF area(x,y,width,height);
    SolidBrush brush(color);
    StringFormat format;
    format.SetAlignment(center?StringAlignmentCenter:StringAlignmentNear);
    format.SetLineAlignment(wrap?StringAlignmentNear:StringAlignmentCenter);
    format.SetTrimming(StringTrimmingNone);
    format.SetFormatFlags(wrap?StringFormatFlagsLineLimit:StringFormatFlagsNoWrap);
    Font* font=nullptr;
    for(REAL candidate=size;candidate>=9.f;candidate-=.75f) {
        font=cached_font(value,candidate,style,9.f);
        RectF measured;
        INT fit=0,lines=0;
        if(g.MeasureString(value.c_str(),int(value.size()),font,area,&format,&measured,&fit,&lines)==Ok &&
           fit>=int(value.size()) && measured.Width<=width+1.f && measured.Height<=height+1.f)break;
    }
    if(font)g.DrawString(value.c_str(),int(value.size()),font,area,&format,&brush);
}

// Edit remains an explicit gate, but switches now apply their own row directly.
// Keep the original batch API available for legacy workflows/tests.
void toggle_achievement_switch(int id) {
    if(!achievement_edit_mode || app.busy || app.game_running || id<0 ||
       id>=So5Achievements::Limit || !app.trophy_catalog[id] ||
       app.trophy_catalog[id]->grade=='P')return;
    achievement_selected.fill(false);
    achievement_selected[id]=true;
    change_achievement_selection(app.trophy_unlocks[id][0]?
        So5AchievementManual::Mode::Locked:So5AchievementManual::Mode::Unlocked);
    achievement_selected.fill(false);
}
void reset_achievement_switch(int id) {
    if(!achievement_edit_mode || app.busy || app.game_running || id<0 ||
       id>=So5Achievements::Limit || !app.trophy_catalog[id] ||
       app.trophy_catalog[id]->grade=='P')return;
    achievement_selected.fill(false);
    achievement_selected[id]=true;
    change_achievement_selection(So5AchievementManual::Mode::Automatic);
    achievement_selected.fill(false);
}
void draw_achievement_switch(Graphics& g,int id,REAL x,REAL top,bool earned,bool editable) {
    const bool active=editable && app.hover==kAchievementSwitchHitBase+id;
    SolidBrush track(!editable?Color(150,44,62,74):earned?
        Color(220,38,126,154):active?Color(220,67,86,98):Color(220,44,62,74));
    rounded(g,RectF(x,top+18,42,21),10,track);
    SolidBrush knob(!editable?Color(255,104,121,133):earned?
        Color(255,94,221,250):Color(255,137,153,164));
    g.FillEllipse(&knob,RectF(x+(earned?23.f:3.f),top+21,15,15));
    if(editable) {
        hit(kAchievementSwitchHitBase+id,x-4,top+12,50,33);
        if(achievement_manual[id].mode!=So5AchievementManual::Mode::Automatic) {
            const int reset=kAchievementAutoHitBase+id;
            SolidBrush bg(app.hover==reset?Color(220,49,75,94):Color(185,30,48,61));
            rounded(g,RectF(x-13,top+52,68,28),9,bg);
            achievement_fit_text(g,loc(L"Auto",L"Auto"),x-10,top+52,62,28,12,Color(255,235,242,247),FontStyleBold,false,true);
            hit(reset,x-13,top+52,68,28);
        }
    }
}
#include "achievement_completion_badge.h"
void draw_achievements(Graphics& g,REAL x,REAL y,REAL width) {
    set_achievement_icon_size(app.ui_scale);
    const auto* heading=ps4rt_localize(app.launcher_language,L"Achievements");
    const Color cyan(255,82,207,244), white(255,239,247,252), muted(255,155,183,199);
    const bool have_edition=!achievement_directory().empty();
    const bool show_completion=have_edition&&achievement_all_natural;
    const REAL badge_width=std::min<REAL>(So5CompletionBadge::Width,width*.35f);
    page_title(g,loc(L"PROGRESSION LOCALE",L"LOCAL PROGRESS"),heading,x,y,width-(show_completion?badge_width+14:0));
    if(show_completion)So5CompletionBadge::Draw(g,RectF(x+width-badge_width,y,badge_width,
        So5CompletionBadge::Height*badge_width/So5CompletionBadge::Width));
    if(!have_edition) {
        text(g,loc(L"Sélectionne ton jeu PS4 pour afficher les succès.",L"Select your PS4 game to view achievements."),
             x,y+84,width,36,16,muted);
        return;
    }
    unsigned unlocked=0, matched=0, total=0;
    for(int id=0;id<So5Achievements::Limit;++id) {
        if(app.trophy_catalog[id])++total;
        if(app.trophy_unlocks[id][0]) {
            ++unlocked;
            if(app.trophy_catalog[id])++matched;
        }
    }
    const auto count=std::to_wstring(total?matched:unlocked)+
        (total?L" / "+std::to_wstring(total):L"")+loc(L" débloqués",L" unlocked");
    const std::wstring psn_label=loc(L"Ordre PSN",L"PSN order"), grade_label=loc(L"Par grade",L"Grade order");
    const REAL psn_width=std::max<REAL>(126,label_width(g,psn_label,15,FontStyleBold)+24);
    const REAL grade_width=std::max<REAL>(126,label_width(g,grade_label,15,FontStyleBold)+24);
    const REAL grade_button=x+width-12-grade_width,psn_button=grade_button-8-psn_width;
    achievement_fit_text(g,count,x+12,y+79,std::max<REAL>(60,psn_button-x-24),28,20,cyan,FontStyleBold);
    button(g,HitAchievementsPsnOrder,psn_label,psn_button,y+76,psn_width,34,!achievement_sort_by_grade);
    button(g,HitAchievementsGradeOrder,grade_label,grade_button,y+76,grade_width,34,achievement_sort_by_grade);
    if(total) {
        SolidBrush track(Color(153,27,51,70)), fill(cyan);
        rounded(g,RectF(x+12,y+115,width-24,6),3,track);
        if(matched)rounded(g,RectF(x+12,y+115,(width-24)*matched/total,6),3,fill);
    }
    const wchar_t* detail=!app.trophy_notice.empty()?app.trophy_notice.c_str():
        app.trophy_read_status>=TROPHY_FILE_BUSY?
        loc(L"Le journal local est inaccessible ou invalide.",L"The local journal is unavailable or invalid."):
        !app.trophy_has_catalog?
        loc(L"Ajoute un catalogue compatible pour afficher les noms et icônes.",L"Add a compatible catalog to show names and icons."):
        loc(L"Les entrées cachées sont révélées au déblocage.",L"Hidden entries are revealed when unlocked.");
    achievement_fit_text(g,detail,x+12,y+127,width-24,28,13,muted);
    const REAL nav_gap=8, nav_width=(width-24-4*nav_gap)/5;
    auto nav=[&](int id,const wchar_t* label,int slot,bool enabled=true,bool selected=false) {
        const REAL bx=x+12+slot*(nav_width+nav_gap);
        const bool hot=enabled && app.hover==id;
        SolidBrush bg(!enabled?Color(115,45,52,61):selected?cyan:hot?Color(220,49,75,94):Color(185,30,48,61));
        rounded(g,RectF(bx,y+163,nav_width,40),10,bg);
        achievement_fit_text(g,label,bx+4,y+165,nav_width-8,36,13,selected?Color(255,2,21,31):white,FontStyleBold,false,true);
        if(enabled)hit(id,bx,y+163,nav_width,40);
    };
    const bool transfer_enabled=!achievement_edit_mode && !app.busy && !app.game_running && achievement_identity_ready;
    nav(HitAchievementsFolder,loc(L"Ouvrir le dossier",L"Open folder"),0);
    nav(HitAchievementsImport,loc(L"Importer",L"Import progress"),1,transfer_enabled);
    nav(HitAchievementsExport,loc(L"Exporter",L"Export progress"),2,transfer_enabled);
    nav(HitAchievementsRefresh,loc(L"Actualiser",L"Refresh"),3,!app.trophy_work_active);
    if(!achievement_edit_mode)nav(HitAchievementsEdit,loc(L"Éditer",L"Edit"),4,achievement_identity_ready && !app.busy && !app.game_running);
    else nav(HitAchievementsDone,loc(L"Terminer",L"Done"),4,true,true);
    REAL row=y+222;
    const REAL grade_x=x+width-achievement_grade_right_offset, title_x=x+82;
    const REAL title_width=std::max<REAL>(42,grade_x-title_x-12);
    const REAL status_x=grade_x+60, status_right=x+width-(achievement_edit_mode?86.f:12.f);
    const REAL status_width=std::max<REAL>(42,status_right-status_x);
    for(const int id:achievement_order()) {
        const auto& entry=app.trophy_catalog[id];
        const bool earned=app.trophy_unlocks[id][0]!=0;
        const REAL top=row;
        row+=achievement_card_height;
        if(!g.IsVisible(RectF(x,top,width,achievement_card_height)))continue;
        const bool concealed=entry && entry->hidden && !earned;
        SolidBrush background(Color(194,8,24,39));
        rounded(g,RectF(x,top,width,achievement_card_height-7),10,background);
        if(earned) {
            SolidBrush edge(Color(220,82,207,244));
            rounded(g,RectF(x+2,top+9,3,achievement_card_height-25),1.5f,edge);
        }
        Bitmap* icon=entry && !concealed?achievement_icon(id,entry->icon):nullptr;
        if(icon && earned)draw_rasterized_artwork(g,icon,x+12,top+10,app.trophy_icon_pixels,app.trophy_icon_pixels);
        else if(icon) draw_locked_achievement_art(g,icon,x+12,top+10);
        else if(concealed) draw_achievement_lock(g,x+12,top+10);
        else {
            SolidBrush tile(Color(255,20,50,67));
            rounded(g,RectF(x+12,top+10,54,54),8,tile);
            const auto grade=entry && !concealed?std::wstring(1,wchar_t(entry->grade)):concealed?L"?":L"V";
            text(g,grade,x+30,top+21,33,30,20,earned?cyan:muted,FontStyleBold);
        }
        const std::wstring title=concealed?
            ps4rt_localize(app.launcher_language,L"Hidden achievement"):
            entry?from_utf8(entry->name.data(),int(entry->name.size())):
            std::wstring(loc(L"Trophée",L"Trophy"))+L" #"+std::to_wstring(id);
        const std::wstring description=entry && !concealed?
            from_utf8(entry->description.data(),int(entry->description.size())):L"";
        if(entry) draw_achievement_grade(g,grade_x,top+21,entry->grade,concealed);
        achievement_fit_text(g,title,title_x,top+6,title_width,42,15,earned?white:muted,FontStyleBold,true);
        achievement_fit_text(g,description,title_x,top+48,title_width,47,12,muted,FontStyleRegular,true);
        const auto* status=ps4rt_localize(app.launcher_language,earned?L"Unlocked":L"Locked");
        achievement_fit_text(g,status,status_x,top+9,status_width,24,12,earned?cyan:muted,FontStyleBold);
        if(earned) {
            // Date and UTC time use separate lines: no truncation in long locales or edit mode.
            const std::wstring date=from_utf8(app.trophy_unlocks[id],10);
            const std::wstring time=from_utf8(app.trophy_unlocks[id]+11,5)+L" UTC";
            achievement_fit_text(g,date,status_x,top+34,status_width,21,11,muted);
            achievement_fit_text(g,time,status_x,top+55,status_width,21,11,muted);
            if(achievement_legacy_unverified[id])
                achievement_fit_text(g,ps4rt_localize(app.launcher_language,L"Legacy (unverified)"),status_x,top+77,status_width,18,11,muted);
            else if(achievement_provenance[id]!=So5AchievementPortable::Provenance::None)
                achievement_fit_text(g,loc(L"Sauvegarde importée",L"Imported backup"),status_x,top+77,status_width,18,11,muted);
            else if(achievement_manual[id].mode==So5AchievementManual::Mode::Unlocked)
                achievement_fit_text(g,loc(L"Manuel",L"Manual"),status_x,top+77,status_width,18,11,muted);
        }
        if(achievement_edit_mode && entry) {
            const bool editable=entry->grade!='P' && !app.game_running && !app.busy;
            draw_achievement_switch(g,id,x+width-64,top,earned,editable);
        }
    }
}

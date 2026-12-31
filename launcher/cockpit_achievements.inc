// SPDX-License-Identifier: GPL-2.0-or-later
// Included by main.cpp inside the launcher's Cockpit namespace.
fs::path achievement_directory() {
    if(!app.game_verified)return {};
    return So5Achievements::Directory(app.root/L"out/CUSA03219/user",app.detected_title_id);
}

constexpr int achievement_card_height=84;
constexpr int achievement_first_row=kHeaderHeight+26+222;
constexpr REAL achievement_icon_size=54;
std::future<std::map<int,std::unique_ptr<Bitmap>>> achievement_warmup;
unsigned achievement_catalog_generation=0;
unsigned achievement_journal_revision=0;
unsigned warming_generation=0;
int warming_icon_pixels=0;
fs::file_time_type achievement_catalog_stamp=fs::file_time_type::min();

fs::file_time_type achievement_catalog_time(const fs::path& directory) {
    if (directory.empty()) return fs::file_time_type::min();
    std::error_code error;
    return fs::last_write_time(directory/So5Achievements::CatalogName,error);
}

void invalidate_achievement_rows(HWND window,const char (&current)[So5Achievements::Limit][21],
                                 TrophyFileResult status) {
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

bool refresh_achievement_journal(HWND window=nullptr) {
    char current[So5Achievements::Limit][21]{};
    const auto directory=achievement_directory();
    const auto status=directory.empty()?TROPHY_FILE_SKIPPED:
        trophy_file_read((directory/So5Achievements::JournalName).c_str(),current);
    const bool changed=status!=app.trophy_read_status ||
        std::memcmp(current,app.trophy_unlocks,sizeof(current))!=0;
    if (changed && window) invalidate_achievement_rows(window,current,status);
    if (changed) ++achievement_journal_revision;
    app.trophy_read_status=status;
    std::memcpy(app.trophy_unlocks,current,sizeof(current));
    return changed;
}

void clear_achievement_icons() {
    app.trophy_icons.clear();
}

void refresh_achievements() {
    const auto directory=achievement_directory();
    const auto catalog=directory.empty()?std::nullopt:
        So5Achievements::ReadCatalog(directory/So5Achievements::CatalogName);
    app.trophy_has_catalog=catalog.has_value();
    app.trophy_catalog=catalog.value_or(So5Achievements::Catalog{});
    app.trophy_directory=directory;
    achievement_catalog_stamp=achievement_catalog_time(directory);
    ++achievement_catalog_generation;
    clear_achievement_icons();
    refresh_achievement_journal();
}

void ensure_achievements(HWND window=nullptr) {
    const auto directory=achievement_directory();
    if (directory!=app.trophy_directory || achievement_catalog_time(directory)!=achievement_catalog_stamp) {
        refresh_achievements();
        if (window) InvalidateRect(window,nullptr,FALSE);
    } else refresh_achievement_journal(window);
}

void import_achievement_journal() {
    const auto directory=achievement_directory();
    if(directory.empty())return;
    const std::wstring title=std::wstring(loc(L"Importer un journal pour ",L"Import a journal for "))+
        app.detected_title_id;
    const auto path=pick_path(false,title.c_str(),true);
    if(path.empty() || directory!=achievement_directory())return;
    char entries[So5Achievements::Limit][21]{};
    const auto read=trophy_file_read(path.c_str(),entries);
    if(read!=TROPHY_FILE_UNCHANGED) {
        app.trophy_notice=loc(L"Journal de succès illisible ou incompatible.",L"The achievement journal is unreadable or incompatible.");
        return;
    }
    std::error_code error;
    fs::create_directories(directory,error);
    const auto result=error?TROPHY_FILE_IO_ERROR:
        trophy_file_merge((directory/So5Achievements::JournalName).c_str(),entries);
    app.trophy_notice=result==TROPHY_FILE_SAVED?
        loc(L"Les anciens succès ont été importés.",L"Previous achievements were imported."):
        result==TROPHY_FILE_UNCHANGED?
        loc(L"Aucun nouveau succès dans ce journal.",L"This journal contains no new achievements."):
        loc(L"Impossible de mettre à jour le journal local.",L"Could not update the local achievement journal.");
    refresh_achievement_journal();
}

int achievements_content_height() {
    int rows=0;
    for(int id=0;id<So5Achievements::Limit;++id)
        if(app.trophy_catalog[id] || app.trophy_unlocks[id][0])++rows;
    return 222+rows*achievement_card_height;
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
    for (int id=0; id<So5Achievements::Limit && row<height-32; ++id) {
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

void draw_achievements(Graphics& g,REAL x,REAL y,REAL width) {
    set_achievement_icon_size(app.ui_scale);
    const auto* heading=ps4rt_localize(app.launcher_language,L"Achievements");
    const Color cyan(255,82,207,244), white(255,239,247,252), muted(255,155,183,199);
    page_title(g,loc(L"PROGRESSION LOCALE",L"LOCAL PROGRESS"),heading,x,y,width);
    const bool have_edition=!achievement_directory().empty();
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
    text(g,count,x+12,y+79,width-24,28,20,cyan,FontStyleBold);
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
    text(g,detail,x+12,y+127,width-24,28,13,muted);
    button(g,HitAchievementsFolder,loc(L"Ouvrir le dossier",L"Open folder"),x+12,y+163,180,40,false);
    button(g,HitAchievementsImport,loc(L"Importer un journal",L"Import journal"),x+206,y+163,210,40,false);
    button(g,HitAchievementsRefresh,loc(L"Actualiser",L"Refresh"),x+430,y+163,140,40,false);
    REAL row=y+222;
    for(int id=0;id<So5Achievements::Limit;++id) {
        const auto& entry=app.trophy_catalog[id];
        const bool earned=app.trophy_unlocks[id][0]!=0;
        if(!entry && !earned)continue;
        const REAL top=row;
        row+=achievement_card_height;
        if(!g.IsVisible(RectF(x,top,width,achievement_card_height)))continue;
        const bool concealed=entry && entry->hidden && !earned;
        SolidBrush background(Color(194,8,24,39));
        rounded(g,RectF(x,top,width,achievement_card_height-7),10,background);
        Bitmap* icon=entry && !concealed?achievement_icon(id,entry->icon):nullptr;
        if(icon)draw_rasterized_artwork(g,icon,x+12,top+10,app.trophy_icon_pixels,app.trophy_icon_pixels);
        else {
            SolidBrush tile(Color(255,20,50,67));
            rounded(g,RectF(x+12,top+10,54,54),8,tile);
            const auto grade=entry && !concealed?std::wstring(1,wchar_t(entry->grade)):concealed?L"?":L"✓";
            text(g,grade,x+30,top+21,33,30,20,earned?cyan:muted,FontStyleBold);
        }
        const std::wstring title=concealed?
            ps4rt_localize(app.launcher_language,L"Hidden achievement"):
            entry?from_utf8(entry->name.data(),int(entry->name.size())):
            std::wstring(loc(L"Trophée",L"Trophy"))+L" #"+std::to_wstring(id);
        const std::wstring description=entry && !concealed?
            from_utf8(entry->description.data(),int(entry->description.size())):L"";
        const auto status=ps4rt_localize(app.launcher_language,earned?L"Unlocked":L"Locked");
        text(g,title,x+82,top+10,width-286,24,15,earned?white:muted,FontStyleBold);
        text(g,description,x+82,top+35,width-286,30,12,muted);
        text(g,status,x+width-193,top+11,181,24,12,earned?cyan:muted);
        if(earned) {
            std::wstring stamp=from_utf8(app.trophy_unlocks[id],16);
            stamp[10]=L' ';
            text(g,stamp+L" UTC",x+width-193,top+35,181,24,11,muted);
        }
    }
}

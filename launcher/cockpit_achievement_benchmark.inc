// SPDX-License-Identifier: GPL-2.0-or-later
// Fixture files and results live under the caller's benchmark directory.
int achievement_click_benchmark(HINSTANCE instance, const fs::path& output,
                                const fs::path& assets, const fs::path& icons,
                                const fs::path& grades={},So5GradeAssets::Style style=So5GradeAssets::Style::Modern) {
    app.root = output.parent_path() / (output.stem().wstring() + L"-fixture");
    app.game_verified = true;
    app.detected_title_id = L"CUSA03219";
    app.detected_game_version = L"01.00";
    app.launcher_language = L"Français";
    const auto directory = achievement_directory();
    const auto set = directory / L"NPWR00000_00";
    const bool real_trp=icons.extension()==L".trp";
    const int bronze=real_trp?18:0, silver=real_trp?20:1, gold=real_trp?21:2, hidden=real_trp?19:3;
    std::error_code error;
    fs::create_directories(set, error);
    if (error) return 2;
    if(!grades.empty()) {
        const auto source=So5GradeAssets::InstalledFolder(grades,style,false);
        if(source.empty())return 2;
        app.trophy_style=style;app.trophy_style_selected=true;
        const auto dest=So5GradeAssets::Folder(trophy_shared_directory(),style);
        fs::create_directories(dest,error);if(error)return 2;
        for(const auto* name:So5GradeAssets::Names) {
            fs::copy_file(source/name,dest/name,fs::copy_options::overwrite_existing,error);
            if(error)return 2;
        }
    }
    fs::remove(directory / So5Achievements::JournalName,error);
    if (error) return 2;
    if(real_trp) {
        app.game_path=icons.parent_path().parent_path().parent_path().wstring();
        if(!So5Achievements::PrepareSharedCatalog(directory,icons,app.detected_title_id,{}))return 2;
        const auto generated=So5Achievements::ResolveLocalCatalog(directory,{},app.detected_title_id,true);
        const auto actual=So5Achievements::ReadCatalog(generated);
        if(!actual || std::count_if(actual->begin(),actual->end(),[](const auto& v){return v.has_value();})!=41) return 2;
        app.scroll[int(Page::Achievements)]=222+26+18*achievement_card_height-12;
    } else {
    for (const auto& entry : {std::pair{L"bronze.png", L"000.png"},
                              {L"silver.png", L"001.png"}, {L"gold.png", L"002.png"},
                              {L"gold.png", L"003.png"}}) {
        fs::copy_file(icons / entry.first, set / entry.second, fs::copy_options::overwrite_existing, error);
        if (error) return 2;
    }
    {
        std::ofstream catalog(directory / So5Achievements::CatalogName);
        catalog << "PS4RT-TROPHIES\t1\nS\t0\tNPWR00000_00\tBenchmark\tBenchmark\n"
                   "T\t0\t0\tB\t\t\t0\tBronze\tFirst expedition\n"
                   "T\t0\t1\tS\t\t\t0\tArgent\tNext destination\n"
                   "T\t0\t2\tG\t\t\t0\tOr\tFinal objective\n"
                   "T\t0\t3\tG\t\t\t1\tHidden\tHidden trophy\n";
        if (!catalog.good()) return 2;
    }
    }
    // Only the isolated benchmark journal is seeded. The owner journal is never read or changed.
    const auto record=[&](int id,char (&journal)[So5Achievements::Limit][21]) {
        std::memcpy(journal[id],"2026-01-03T19:00:00Z",21);
    };
    char initial[So5Achievements::Limit][21]{};
    record(bronze,initial); record(gold,initial);
    if(trophy_file_merge((directory/So5Achievements::JournalName).c_str(),initial)!=TROPHY_FILE_SAVED) return 2;
    GdiplusStartupInput input;
    if (GdiplusStartup(&app.gdiplus_token, &input, nullptr) != Ok) return 2;
    app.background.reset(Image::FromFile((assets / L"launcher/assets/launcher-background.png").c_str()));
    app.launcher_icon.reset(Image::FromFile((assets / L"launcher/assets/launcher-icon.png").c_str()));
    app.game_logo.reset(Image::FromFile((assets / L"launcher/assets/star-ocean-logo.png").c_str()));
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.lpszClassName = L"SO5AchievementClickBenchmark";
    RegisterClassExW(&wc);
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"SO5 achievement benchmark",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1360, 760, nullptr, nullptr, instance, nullptr);
    if (!window) return 2;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    std::ofstream report(output);
    bool target_met=true;
    report << "{\"real_trp\":" << (real_trp?"true":"false")
           << ",\"real_grade_pack\":" << (!grades.empty()?"true":"false") << ",\"samples\":[";
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    bool ok = true, first = true;
    const auto click = [&](int id) {
        const auto button = std::find_if(app.hits.begin(), app.hits.end(),
                                         [&](const auto& item) { return item.first == id; });
        if (button == app.hits.end()) return false;
        const RECT bounds = button->second;
        SendMessageW(window, WM_LBUTTONUP, 0,
                     MAKELPARAM((bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2));
        UpdateWindow(window);
        return GdiFlush() != FALSE;
    };
    const auto verify_badge=[&](const PaintSurface* surface,int id,int width,int row,bool hidden_badge) {
        if(!surface || !app.trophy_catalog[id])return false;
        const char grade=app.trophy_catalog[id]->grade;
        if(!grades.empty()) {
            auto* raster=achievement_grade_bitmap(grade,hidden_badge);
            if(!raster)return false;
            const int origin_x=int(std::round((int(width/app.ui_scale)-42-achievement_grade_right_offset-3)*app.ui_scale));
            const int origin_y=int(std::round((row+17)*app.ui_scale));
            int verified=0;
            const int stride=hidden_badge?1:3; // Legacy hidden icon has very few fully opaque pixels.
            for(int y=2;y<achievement_grade_pixels-2;y+=stride)
                for(int x=2;x<achievement_grade_pixels-2;x+=stride) {
                    Color expected,actual;
                    if(raster->GetPixel(x,y,&expected)!=Ok || expected.GetA()!=255)continue;
                    if(surface->bitmap->GetPixel(origin_x+x,origin_y+y,&actual)!=Ok ||
                       actual.GetValue()!=expected.GetValue())return false;
                    ++verified;
                }
            return verified>=3;
        }
        const int badge_x=int(std::round((int(width/app.ui_scale)-42-achievement_grade_right_offset+17)*app.ui_scale));
        const int badge_y=int(std::round((row+17+11)*app.ui_scale));
        Color badge;
        return surface->bitmap->GetPixel(badge_x,badge_y,&badge)==Ok &&
               badge.GetValue()==achievement_grade_color(grade,hidden_badge).GetValue();
    };
    for (const auto& [width, height] : {std::pair{1360,760}, {1720,1040}}) {
        SetWindowPos(window, nullptr, 0, 0, width, height, SWP_NOACTIVATE | SWP_NOZORDER);
        InvalidateRect(window, nullptr, FALSE);
        UpdateWindow(window);
        SendMessageW(window, WM_TIMER, 8, 0);
        finish_achievement_warmup();
        SendMessageW(window, WM_TIMER, 8, 0);
        std::vector<double> samples;
        double first_click_ms = 0;
        int prepared_clicks = 0;
        for (int i = 0; i < 105; ++i) {
            ok &= click(HitHome);
            LARGE_INTEGER begin{}, end{};
            QueryPerformanceCounter(&begin);
            ok &= click(HitAchievements);
            QueryPerformanceCounter(&end);
            const double elapsed=(end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart;
            if (i==0) first_click_ms=elapsed;
            const auto* displayed=drawing_cache.canvas_dirty?drawing_cache.achievements.surface.get():
                                                             drawing_cache.canvas.get();
            if (i>=5 && drawing_cache.canvas_dirty) ++prepared_clicks;
            ok &= app.page == Page::Achievements && !app.trophy_icons.contains(hidden);
            for (int id : {bronze,silver,gold}) {
                const auto icon = app.trophy_icons.find(id);
                if (icon==app.trophy_icons.end() || !icon->second || !displayed) {
                    ok=false;
                    continue;
                }
                const int center=app.trophy_icon_pixels/2;
                const int x=int(std::round(54*app.ui_scale))+center;
                const int row=achievement_first_row+id*achievement_card_height-app.scroll[int(Page::Achievements)];
                const int y=int(std::round((row+10)*app.ui_scale))+center;
                Color expected, actual;
                ok &= icon->second->GetPixel(center,center,&expected)==Ok &&
                      displayed->bitmap->GetPixel(x,y,&actual)==Ok && expected.GetA()==255;
                if(id==silver) {
                    const int gray=int(.299f*expected.GetR()+.587f*expected.GetG()+.114f*expected.GetB());
                    ok &= std::abs(int(actual.GetR())-gray)<=2 && actual.GetR()==actual.GetG() && actual.GetG()==actual.GetB();
                } else ok &= expected.GetValue()==actual.GetValue();
                ok &= verify_badge(displayed,id,width,row,false);
            }
            if(displayed) {
                const int row=achievement_first_row+hidden*achievement_card_height-app.scroll[int(Page::Achievements)];
                Color lock;
                ok &= displayed->bitmap->GetPixel(int(std::round(74*app.ui_scale)),
                      int(std::round((row+10+31)*app.ui_scale)),&lock)==Ok &&
                      lock.GetValue()==Color(255,155,183,199).GetValue();
                ok &= verify_badge(displayed,hidden,width,row,true);
            } else ok=false;
            if (i >= 5) samples.push_back(elapsed);
        }
        // Optional visual evidence from the exact retained Windows frame, outside the timed interval.
        if(real_trp && width==1360 && drawing_cache.achievements.surface) {
            const CLSID bmp={0x557cf400,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
            drawing_cache.achievements.surface->bitmap->Save((output.parent_path()/L"real-trp-grade-states.bmp").c_str(),&bmp,nullptr);
        }
        std::sort(samples.begin(), samples.end());
        target_met &= samples[94]<=3.0 && prepared_clicks==100;
        if (!first) report << ',';
        first = false;
        report << "{\"width\":" << width << ",\"height\":" << height << ",\"count\":" << samples.size()
               << ",\"prepared_clicks\":" << prepared_clicks
               << ",\"first_click_ms\":" << first_click_ms
               << ",\"p50_ms\":" << samples[49] << ",\"p95_ms\":" << samples[94]
               << ",\"max_ms\":" << samples.back() << '}';
    }
    const bool icons_verified=ok;
    {
        char incoming[So5Achievements::Limit][21]{};
        record(hidden,incoming);
        ok &= trophy_file_merge((directory/So5Achievements::JournalName).c_str(),incoming)==TROPHY_FILE_SAVED;
    }
    SendMessageW(window,WM_TIMER,7,0);
    RECT dirty{};
    const bool partial_unlock=GetUpdateRect(window,&dirty,FALSE) && dirty.top>kHeaderHeight;
    UpdateWindow(window);
    const bool revealed=app.trophy_unlocks[hidden][0] && app.trophy_icons.contains(hidden) && app.trophy_icons.at(hidden);
    // Compare the retained surface after the journal refresh to a full paint at identical state.
    RECT client{};
    GetClientRect(window,&client);
    bool matches=false;
    {
        Bitmap full(client.right,client.bottom,PixelFormat32bppPARGB);
        {
            Graphics g(&full);
            render_launcher(g,client.right,client.bottom);
        }
        matches=drawing_cache.canvas &&
                same_launcher_pixels(*drawing_cache.canvas->bitmap,full,client.right,client.bottom);
    }
    if(real_trp && drawing_cache.canvas) {
        const CLSID bmp={0x557cf400,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
        drawing_cache.canvas->bitmap->Save((output.parent_path()/L"real-trp-revealed.bmp").c_str(),&bmp,nullptr);
    }
    // Separately test the top viewport (Platinum) at both window sizes. It
    // remains genuinely locked in this fixture; never synthesize its unlock.
    report << "],\"platinum_samples\":[";
    bool platinum_ok=true;
    if(real_trp) {
        bool first_platinum=true;
        for(const auto& [width,height]:{std::pair{1360,760},{1720,1040}}) {
            click(HitHome);
            app.scroll[int(Page::Achievements)]=0;
            SetWindowPos(window,nullptr,0,0,width,height,SWP_NOACTIVATE|SWP_NOZORDER);
            InvalidateRect(window,nullptr,FALSE);UpdateWindow(window);
            SendMessageW(window,WM_TIMER,8,0);finish_achievement_warmup();SendMessageW(window,WM_TIMER,8,0);
            std::vector<double> samples;
            unsigned prepared=0;
            for(int i=0;i<105;++i) {
                platinum_ok &= click(HitHome);
                LARGE_INTEGER begin{},end{};QueryPerformanceCounter(&begin);
                platinum_ok &= click(HitAchievements);QueryPerformanceCounter(&end);
                const auto* displayed=drawing_cache.canvas_dirty?drawing_cache.achievements.surface.get():drawing_cache.canvas.get();
                if(i>=5 && drawing_cache.canvas_dirty)++prepared;
                platinum_ok &= app.trophy_catalog[0] && app.trophy_catalog[0]->grade=='P' &&
                               !app.trophy_unlocks[0][0] && verify_badge(displayed,0,width,achievement_first_row,false);
                auto it=app.trophy_icons.find(0);
                if(it==app.trophy_icons.end()||!it->second||!displayed)platinum_ok=false;
                else {
                    Color source,gray;const int center=app.trophy_icon_pixels/2;
                    platinum_ok &= it->second->GetPixel(center,center,&source)==Ok &&
                        displayed->bitmap->GetPixel(int(std::round(54*app.ui_scale))+center,
                        int(std::round((achievement_first_row+10)*app.ui_scale))+center,&gray)==Ok &&
                        gray.GetR()==gray.GetG() && gray.GetG()==gray.GetB();
                }
                if(i>=5)samples.push_back((end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart);
            }
            std::sort(samples.begin(),samples.end());
            target_met &= samples[94]<=3.0 && prepared==100;
            if(!first_platinum)report<<',';first_platinum=false;
            report << "{\"width\":"<<width<<",\"height\":"<<height<<",\"count\":100,\"prepared_clicks\":"
                   <<prepared<<",\"p50_ms\":"<<samples[49]<<",\"p95_ms\":"<<samples[94]<<",\"max_ms\":"<<samples.back()<<'}';
            if(width==1360 && drawing_cache.achievements.surface) {
                const CLSID bmp={0x557cf400,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
                drawing_cache.achievements.surface->bitmap->Save((output.parent_path()/L"real-trp-platinum.bmp").c_str(),&bmp,nullptr);
            }
        }
        ok &= platinum_ok;
    }
    report << "],\"launcher_navigation\":[";
    bool navigation_ok=true;
    if(real_trp && !grades.empty() && style==So5GradeAssets::Style::Modern) {
        struct Target { int hit; Page page; const char* name; };
        const Target tabs[]={{HitHome,Page::Home,"home"},{HitGame,Page::Game,"game"},
            {HitAchievements,Page::Achievements,"achievements"},{HitCheats,Page::Cheats,"cheats"},
            {HitTweaks,Page::Tweaks,"tweaks"},{HitMods,Page::Mods,"mods"},{HitVideo,Page::Video,"video"},
            {HitControls,Page::Controls,"controls"},{HitAdvanced,Page::Advanced,"advanced"},{HitLogs,Page::Logs,"logs"}};
        bool first_nav=true;
        // Test the production Rich Edit console, including visibility across cached page changes.
        const bool rich_console=app.log_console.Handle()!=nullptr || app.log_console.Create(window);
        navigation_ok &= rich_console;
        const auto drain_cheats=[&] {
            if(app.cheat_thread.joinable())app.cheat_thread.join();
            MSG message{};
            while(PeekMessageW(&message,window,WM_CHEATS_READY,WM_CHEATS_READY,PM_REMOVE))DispatchMessageW(&message);
        };
        for(const auto& [width,height]:{std::pair{1360,760},{1720,1040}}) {
            SetWindowPos(window,nullptr,0,0,width,height,SWP_NOACTIVATE|SWP_NOZORDER);
            InvalidateRect(window,nullptr,FALSE);UpdateWindow(window);
            for(const auto& t:tabs) {
                std::vector<double> samples;
                unsigned cached=0;
                for(int i=0;i<35;++i) {
                    const int back=t.hit==HitHome?HitAchievements:HitHome;
                    navigation_ok &= click(back);
                    if(t.hit==HitAchievements || back==HitAchievements) {
                        SendMessageW(window,WM_TIMER,8,0);finish_achievement_warmup();SendMessageW(window,WM_TIMER,8,0);
                    }
                    LARGE_INTEGER begin{},end{};QueryPerformanceCounter(&begin);
                    navigation_ok &= click(t.hit);QueryPerformanceCounter(&end);
                    navigation_ok &= app.page==t.page;
                    if(rich_console)navigation_ok &= bool(GetWindowLongPtrW(app.log_console.Handle(),GWL_STYLE)&WS_VISIBLE)==(t.page==Page::Logs);
                    if(i>=5){samples.push_back((end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart);cached+=drawing_cache.navigation_presented;}
                    if(i==34 && drawing_cache.navigation_presented) {
                        auto& retained=drawing_cache.navigation[int(t.page)];
                        Bitmap full(width,height,PixelFormat32bppPARGB);
                        {Graphics g(&full);render_launcher(g,width,height);}
                        navigation_ok &= retained.surface && same_launcher_pixels(*retained.surface->bitmap,full,width,height);
                    }
                    if(t.hit==HitCheats)drain_cheats();
                }
                std::sort(samples.begin(),samples.end());
                if(!first_nav)report<<',';first_nav=false;
                report<<"{\"tab\":\""<<t.name<<"\",\"width\":"<<width<<",\"height\":"<<height
                      <<",\"count\":"<<samples.size()<<",\"cached_clicks\":"<<cached<<",\"p50_ms\":"<<samples[14]
                      <<",\"p95_ms\":"<<samples[28]<<",\"max_ms\":"<<samples.back()<<'}';
            }
        }
        drain_cheats();
        ok &= navigation_ok;
    }
    report << "],\"launcher_navigation_verified\":" << (navigation_ok?"true":"false")
           << ",\"platinum_verified\":" << (platinum_ok?"true":"false")
           << ",\"icons_verified\":" << (icons_verified ? "true" : "false")
           << ",\"unlock_partial_redraw\":" << (partial_unlock ? "true" : "false")
           << ",\"hidden_icon_revealed\":" << (revealed ? "true" : "false")
           << ",\"unlock_matches_full_repaint\":" << (matches ? "true" : "false")
           << ",\"target_p95_3ms\":" << (target_met ? "true" : "false") << "}\n";
    report.flush();
    DestroyWindow(window);
    finish_achievement_warmup();
    clear_achievement_icons();
    drawing_cache.Clear();
    app.game_logo.reset(); app.launcher_icon.reset(); app.background.reset();
    GdiplusShutdown(app.gdiplus_token);
    return ok && partial_unlock && revealed && matches && target_met && report.good() ? 0 : 3;
}

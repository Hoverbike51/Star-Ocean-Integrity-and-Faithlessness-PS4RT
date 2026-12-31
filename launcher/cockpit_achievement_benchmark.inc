// SPDX-License-Identifier: GPL-2.0-or-later
// Fixture files and results live under the caller's benchmark directory.
int achievement_click_benchmark(HINSTANCE instance, const fs::path& output,
                                const fs::path& assets, const fs::path& icons) {
    app.root = output.parent_path() / (output.stem().wstring() + L"-fixture");
    app.game_verified = true;
    app.detected_title_id = L"CUSA03219";
    app.detected_game_version = L"01.00";
    app.launcher_language = L"Français";
    const auto directory = achievement_directory();
    const auto set = directory / L"NPWR00000_00";
    std::error_code error;
    fs::create_directories(set, error);
    if (error) return 2;
    fs::remove(directory / So5Achievements::JournalName,error);
    if (error) return 2;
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
    report << "{\"samples\":[";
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
            ok &= app.page == Page::Achievements && !app.trophy_icons.contains(3);
            for (int id = 0; id < 3; ++id) {
                const auto icon = app.trophy_icons.find(id);
                if (icon==app.trophy_icons.end() || !icon->second || !displayed) {
                    ok=false;
                    continue;
                }
                const int center=app.trophy_icon_pixels/2;
                const int x=int(std::round(54*app.ui_scale))+center;
                const int y=int(std::round((achievement_first_row+id*achievement_card_height+10)*app.ui_scale))+center;
                Color expected, actual;
                ok &= icon->second->GetPixel(center,center,&expected)==Ok &&
                      displayed->bitmap->GetPixel(x,y,&actual)==Ok &&
                      expected.GetA()==255 && expected.GetValue()==actual.GetValue();
            }
            if (i >= 5) samples.push_back(elapsed);
        }
        std::sort(samples.begin(), samples.end());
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
        std::ofstream journal(directory / So5Achievements::JournalName);
        journal << "{\"unlocked\":{\"003\":\"2026-01-03T19:00:00Z\"}}";
        ok &= journal.good();
    }
    SendMessageW(window,WM_TIMER,7,0);
    RECT dirty{};
    const bool partial_unlock=GetUpdateRect(window,&dirty,FALSE) && dirty.top>kHeaderHeight;
    UpdateWindow(window);
    const bool revealed=app.trophy_unlocks[3][0] && app.trophy_icons.contains(3) && app.trophy_icons.at(3);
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
    report << "],\"icons_verified\":" << (icons_verified ? "true" : "false")
           << ",\"unlock_partial_redraw\":" << (partial_unlock ? "true" : "false")
           << ",\"hidden_icon_revealed\":" << (revealed ? "true" : "false")
           << ",\"unlock_matches_full_repaint\":" << (matches ? "true" : "false") << "}\n";
    report.flush();
    DestroyWindow(window);
    finish_achievement_warmup();
    clear_achievement_icons();
    drawing_cache.Clear();
    app.game_logo.reset(); app.launcher_icon.reset(); app.background.reset();
    GdiplusShutdown(app.gdiplus_token);
    return ok && partial_unlock && revealed && matches && report.good() ? 0 : 3;
}

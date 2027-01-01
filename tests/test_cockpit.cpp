// Exercise the actual native menu/layout and input code, without guest data or a GPU.
#include "../gpu/shim/ps4rt_overlay.cpp"
#include <cassert>
#include "imgui_cpu_capture.h"
extern "C" void test_gpu_cheat_fixture();

int main(int argc,char** argv) {
    const wchar_t* languages[]={L"English",L"Français",L"Español",L"Português",L"Português (Brasil)",L"Italiano",L"Deutsch",L"Русский",L"简体中文",L"繁體中文",L"한국어",L"日本語"};
    const char* resumes[]={"Resume","Reprendre","Continuar","Retomar","Continuar","Riprendi","Fortsetzen","Продолжить","继续游戏","繼續遊戲","계속하기","ゲームに戻る"};
    const int language=argc>1?std::atoi(argv[1]):0;assert(language>=0 && language<12);
    SetEnvironmentVariableW(L"SO5_UI_LANGUAGE",languages[language]);
    const auto config=std::filesystem::temp_directory_path()/("so5-cockpit-"+std::to_string(GetCurrentProcessId())+".ini");
    _putenv_s("PS4RT_CONFIG",config.string().c_str());
    const auto trophy_test=config.parent_path()/ ("so5-cockpit-trophy-"+std::to_string(GetCurrentProcessId()));
    assert(std::filesystem::create_directory(trophy_test));
    auto journal=trophy_test/"journal.json",grant=trophy_test/"grant.json",pending=trophy_test/"pending.json";
    // Isolated fixture for the unified local journal (never player data).
    TrophyJournal local_fixture{};
    std::memcpy(local_fixture.natural[1],"2026-01-01T10:00:00Z",21);
    std::memcpy(local_fixture.authorized[2],"2026-01-01T10:00:00Z",21);
    assert(trophy_journal_publish(journal.c_str(),&local_fixture)==TROPHY_FILE_SAVED);
    {std::ofstream(pending)<<R"({"unlocked":{"002":"2026-01-01T10:00:00Z","004":"2026-01-01T10:00:00Z"}})";}
    SetEnvironmentVariableW(So5Achievements::JournalEnvironment,journal.c_str());
    SetEnvironmentVariableW(So5Achievements::CatalogEnvironment,nullptr);
    SetEnvironmentVariableW(L"SO5_TROPHY_GRANTED_FILE",grant.c_str());
    SetEnvironmentVariableW(L"SO5_TROPHY_PENDING_FILE",pending.c_str());
    SetEnvironmentVariableW(L"SO5_TROPHY_MANUAL_IDS",L"3");
    SetEnvironmentVariableW(L"SO5_TROPHY_STYLE",L"generic");
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    Ps4RtOverlay::ConfigureMenuAppearance();
    io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
    auto& s=Ps4RtSettings::Get();
    s.native_scene=true;s.display_window_modes=Ps4RtOutput::Fitting(3840,2160);
    s.display_fullscreen_modes=s.display_window_modes.load();s.output_res=3;
    using namespace Ps4RtOverlay;
    assert(TrophyState(true).Total()==3 && !TrophyState().Unlocked(0));
    for(int id=0;id<TrophyUi::Count;++id)assert(TrophyCatalog()[id]);
    assert(TrophyState().Unlocked(1)&&TrophyState().Unlocked(2)&&TrophyState().Unlocked(3)&&!TrophyState().Unlocked(4));
    assert(TrophyUi::ParseIdList("2,3,40").size()==3);
    for(const char* invalid:{"2,2","-1","41","2,","2,,3","2x"})assert(TrophyUi::ParseIdList(invalid).empty());
    QueuePendingTrophies();QueuePendingTrophies();
    TrophyUi::Event completed{-1,false};
    auto event=queued_trophies.Tick(100,true,&completed);
    assert(event&&event->started&&event->event.id==2&&event->total==1750&&completed.id==-1);
    assert(!queued_trophies.Tick(1000,false,&completed)&&queued_trophies.Pending());
    event=queued_trophies.Tick(2000,true,&completed);assert(event&&event->elapsed==0);
    for(int ms=2100;ms<=3800;ms+=100)event=queued_trophies.Tick(ms,true,&completed);
    assert(!event&&completed.id==2&&completed.imported&&!queued_trophies.Pending());
    AckTrophy(completed);
    char pending_state[128][21]{};assert(trophy_file_read(pending.c_str(),pending_state)==TROPHY_FILE_UNCHANGED);
    assert(!pending_state[2][0]&&pending_state[4][0]);
    assert(queued_trophies.Push(1,false)&&!queued_trophies.Push(1,true));
    event=queued_trophies.Tick(4000,true,&completed);assert(event&&event->total==3500);
    for(int ms=4100;ms<=7500;ms+=100)event=queued_trophies.Tick(ms,true,&completed);
    assert(!event&&completed.id==1&&!completed.imported);
    assert(TrophyUi::Opacity({{1,false},0,3500,false})==0.f);
    assert(TrophyUi::Opacity({{1,false},1750,3500,false})==1.f);
    // Real bounded PNG decode/gray conversion from an isolated fabricated image.
    const auto png=trophy_test/"sample.png";
    constexpr unsigned char image_bytes[]={137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, 2, 0, 0, 0, 1, 8, 6, 0, 0, 0, 244, 34, 127, 138, 0, 0, 0, 14, 73, 68, 65, 84, 120, 156, 99, 248, 207, 192, 240, 31, 4, 1, 16, 248, 3, 253, 78, 149, 193, 111, 0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130};
    {std::ofstream file(png,std::ios::binary);file.write(reinterpret_cast<const char*>(image_bytes),sizeof(image_bytes));}
    TrophyTexture color,gray;
    LoadTrophyTexture(color,png);LoadTrophyTexture(gray,png,true);
    assert(color.texture && gray.texture && color.dimensions.x==2 && color.dimensions.y==1);
    const auto* original=static_cast<const unsigned char*>(color.texture->GetPixels());
    const auto* grayscale=static_cast<const unsigned char*>(gray.texture->GetPixels());
    assert(original[0]==255&&original[1]==0&&original[4]==0&&original[5]==255);
    for(int at:{0,4})assert(grayscale[at]==grayscale[at+1]&&grayscale[at+1]==grayscale[at+2]&&grayscale[at+3]==255);
    ImGui::UnregisterUserTexture(color.texture);IM_DELETE(color.texture);
    ImGui::UnregisterUserTexture(gray.texture);IM_DELETE(gray.texture);
    for(auto key:{L"Achievements",L"PSN order",L"Grade order",L"Hidden achievement",L"Unlocked",L"Locked",L"Achievement unlocked",L"Trophy volume",L"Test sound",L"Legacy (unverified)"}) {
        auto value=ps4rt_localize(languages[language],key);assert(value&&*value);
        if(language)assert(std::wcscmp(value,key));
    }
    for (const auto* key : {L"Show GPU model",L"Show CPU model",L"Top center",L"Bottom center",
        L"Spatial anti-aliasing (FXAA)",
        L"Optional SDR edge smoothing, including the HUD. May soften fine details.",
        L"Custom 3D aspect: restart to change ratio. Menus and videos retain their proportions."}) {
        const auto* text=ps4rt_localize(languages[language],key);
        assert(text && *text);
        if(language) assert(std::wcscmp(text,key));
    }
    assert(!std::strcmp(UpscalerLabel(Ps4RtSettings::UpscalerFsr3),"AMD FSR 3.1.5"));
    assert(!std::strcmp(UpscalerLabel(Ps4RtSettings::UpscalerFsr4),"AMD FSR 4 v7 (INT8)"));
    assert(!std::strcmp(UpscalerLabel(Ps4RtSettings::UpscalerFsrSdk24),"AMD FSR 4.1.2"));
    assert(ReconstructionLabel(0)=="Native · NO PRESET");
    assert(ReconstructionLabel(Ps4RtPerfStats::ReconstructionState(Ps4RtSettings::UpscalerDlss,0))=="DLAA");
    assert(ReconstructionLabel(Ps4RtPerfStats::ReconstructionState(Ps4RtSettings::UpscalerTaa,0))=="TAA · NO PRESET");
    for(int provider:{Ps4RtSettings::UpscalerFsr3,Ps4RtSettings::UpscalerFsr4,Ps4RtSettings::UpscalerDlss}) {
        for(int preset=1;preset<Ps4RtSettings::PresetCount;++preset) {
            const auto text=ReconstructionLabel(Ps4RtPerfStats::ReconstructionState(provider,preset));
            assert(text.find(" · ")!=std::string::npos && text.find("NO PRESET")==std::string::npos);
            assert(text.find("DLAA")==std::string::npos);
        }
    }
    assert(!std::strcmp(Tr(L"Resume",L"Reprendre"),resumes[language]));
      for (const auto* text:{L"Tweaks",L"Camera fixes",L"HUD adjust",
          L"Configure before launch. During play, use Tweaks in the in-game menu.",
          L"Softens positional camera follow. Original restores the game setting.",
          L"During exploration, use D-pad left/right or O/P to change leader. Your choice is saved.",
          L"HUD layout saved for the next launch.",L"Change leader during exploration",L"This patch is unavailable for the prepared game version.",
          L"After changing leader, move clear of a zone entrance before using it. Story transitions remain unchanged.",
          L"Exploration leader",L"Exploration leader unavailable in the current scene.",
          L"Your exploration choice is saved. The game returns control to Fidel at area transitions to prevent issues.\nYou can choose a different leader again after the transition. Menu choices apply after Resume.",
          L"Resume to apply the selected exploration leader.",L"Leader changed.",
          L"Leader change refused. See Logs and diagnostics.",
          L"Camera follow",L"Light damping",L"Damped follow",
        L"Adjusts positional follow damping immediately. Rotation controls and native collisions are unchanged. Original restores the game setting."}) {
        const auto* localized=ps4rt_localize(languages[language],text);
        assert(localized && *localized);
        if(!std::wcscmp(text,L"Your exploration choice is saved. The game returns control to Fidel at area transitions to prevent issues.\nYou can choose a different leader again after the transition. Menu choices apply after Resume.")) {
            const auto* line=std::wcschr(localized,L'\n');
            assert(line && line!=localized && line[1] && !std::wcschr(line+1,L'\n'));
            if(!language)assert(!std::wcsncmp(line+1,L"You can choose",14));
        }
        if(language) assert(std::wcscmp(localized,text));
    }
    for(const auto& d:So5Cheats::Definitions) {
        const auto* title=ps4rt_localize(languages[language],d.title);
        const auto* detail=ps4rt_localize(languages[language],d.detail);
        assert(title[0]&&detail[0]);
        if(language){assert(std::wcscmp(title,d.title));assert(std::wcscmp(detail,d.detail));}
        if(d.warning){
            const auto* warning=ps4rt_localize(languages[language],d.warning);assert(warning[0]);
            if(language)assert(std::wcscmp(warning,d.warning));
        }
    }
    if(language) assert(std::strcmp(Tr(L"Output resolution",L"Résolution de sortie"),"Output resolution"));
    for(const wchar_t* text:{L"Applied render resolution",
        L"Requires an output resolution of at least 1080p.",
        L"Without reconstruction, choose the internal resolution manually. The UI keeps the output resolution. With FSR or DLSS, quality presets control the internal resolution.",
        L"HUD layout",L"Select a HUD preset",L"Refresh presets",L"Open HUD presets folder",
        L"Could not open the HUD presets folder.",L"Ready",L"Controller shortcut R2 + L2",
        L"Scanning HUD presets…",L"Applying HUD layout…",L"HUD layout queued for the next frame.",
        L"HUD layout could not be changed. See Logs and diagnostics.",
        L"Place exported JSON presets in the game’s hud-presets folder. Incompatible presets are disabled."}) {
        const auto* localized=ps4rt_localize(languages[language],text);assert(localized&&*localized);
        if(language)assert(std::wcscmp(localized,text));
    }
    initialized=true;SetOpen(true);
    test_gpu_cheat_fixture();
    std::array<float,9> tab_text_widths{};
    int focus_fixture_tab=-1;
    const auto frame=[&] {
        io.DeltaTime=1.0f/60;ImGui::NewFrame();
        if(focus_fixture_tab>=0) {
            for(auto* child:GImGui->Windows)if(std::strstr(child->Name,"##cockpit-tabs")) {
                const auto id=ImHashStr("###cockpit-tab",0,child->GetID(focus_fixture_tab));
                ImGui::SetFocusID(id,child);
                GImGui->NavCursorVisible=true;
                break;
            }
        }
        Menu();
        const auto labels=CockpitTabLabels();
        for(size_t i=0;i<labels.size();++i) {
            assert(labels[i] && *labels[i] && !std::strchr(labels[i],'\n'));
            tab_text_widths[i]=ImGui::CalcTextSize(labels[i]).x;
        }
        ImGui::Render();
        for(auto* texture:ImGui::GetPlatformIO().Textures) {
            if(texture->Status==ImTextureStatus_WantCreate) texture->SetTexID(ImTextureID(reinterpret_cast<uintptr_t>(texture)));
            if(texture->Status==ImTextureStatus_WantCreate || texture->Status==ImTextureStatus_WantUpdates) texture->SetStatus(ImTextureStatus_OK);
        }
        assert(ImGui::GetDrawData()->CmdListsCount>0 && ImGui::GetDrawData()->TotalVtxCount>0);
        const auto* window=ImGui::FindWindowByName("##so5-cockpit");assert(window);
        assert(window->Pos.x>=0 && window->Pos.y>=0);
        assert(window->Pos.x+window->Size.x<=io.DisplaySize.x+1);
        assert(window->Pos.y+window->Size.y<=io.DisplaySize.y+1);
        for(int i=0;i<GImGui->Tables.GetBufSize();++i) {
            const auto* table=GImGui->Tables.GetByIndex(i);
            if(table->LastFrameActive!=GImGui->FrameCount || table->ColumnsCount!=2) continue;
            const float total=table->Columns[0].WidthGiven+table->Columns[1].WidthGiven;
            assert(table->Columns[0].WidthGiven>total*.35f && table->Columns[1].WidthGiven>total*.35f);
        }
    };
    for(const auto size:{ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600)}) {
        io.DisplaySize=size;
        for(int tab=0;tab<9;++tab) {requested_tab=tab;frame();frame();assert(s.menu_tab==tab);}
    }
    // Match production UI scaling, exercising the real localized font at HD,
    // 4K, smaller windows and the narrowest fallback. Confirm the actual child
    // remains a single row and all full labels fit their buttons without wrapping.
    for(const auto size:{ImVec2(1920,1080),ImVec2(3840,2160),ImVec2(1280,720),ImVec2(800,600),ImVec2(640,480)}) {
        io.DisplaySize=size;
        const float scale=std::max(size.y/1080.0f,.75f);
        ImGui::GetStyle().ScaleAllSizes(scale/base_scale);
        ImGui::GetStyle().FontScaleMain=scale;
        base_scale=scale;
        for(int tab:{0,5}) {
            requested_tab=tab;frame();frame();
            const auto* window=ImGui::FindWindowByName("##so5-cockpit");assert(window);
            assert(window->Size.x>=std::min(1460*scale,size.x*.96f)-1);
            assert(window->Size.y>=std::min(960*scale,size.y*.94f)-1);
            const ImGuiWindow* strip=nullptr;
            for(const auto* child:GImGui->Windows)
                if(child->Active&&std::strstr(child->Name,"##cockpit-tabs")) {strip=child;break;}
            assert(strip);
            const auto layout=LayoutCockpitTabs(tab_text_widths,strip->Size.x,base_scale);
            for(size_t i=0;i<tab_text_widths.size();++i)
                assert(layout.widths[i]>=tab_text_widths[i]+2*layout.padding);
            assert(strip->ContentSize.y<=std::max(44*scale,ImGui::GetFrameHeight())+2*layout.edge+2*scale);
            assert(strip->ScrollMax.y<=1.f);
            if(size.x>=1280) assert(!layout.overflow);
            if(layout.overflow) {
                assert(strip->ScrollbarX);
                float left=layout.edge;
                for(int id:cockpit_tab_order) {
                    if(id==tab)break;
                    left+=layout.widths[id]+layout.gap;
                }
                // The selected full button is in the viewport after scrolling.
                assert(left+2>=strip->Scroll.x);
                assert(left+layout.widths[tab]<=strip->Scroll.x+strip->InnerRect.GetWidth()+2);
            } else assert(strip->ScrollMax.x<=1.f);
            assert(s.menu_tab==tab);
        }
        // Give the real middle tab keyboard/gamepad focus and measure the
        // actual cursor outline's draw-list geometry against both adjacent boxes.
        constexpr int focused_tab=6;
        requested_tab=focused_tab;frame();frame();
        focus_fixture_tab=focused_tab;frame();focus_fixture_tab=-1;
        ImGuiWindow* focused_strip=nullptr;
        for(auto* child:GImGui->Windows)
            if(child->Active&&std::strstr(child->Name,"##cockpit-tabs")) {focused_strip=child;break;}
        assert(focused_strip);
        const auto focused_layout=LayoutCockpitTabs(tab_text_widths,focused_strip->Size.x,base_scale);
        const auto nav_col=ImGui::GetColorU32(ImGuiCol_NavCursor);
        float outline_left=FLT_MAX,outline_right=-FLT_MAX,outline_top=FLT_MAX,outline_bottom=-FLT_MAX;
        unsigned outline_vertices=0;
        for(const auto& v:focused_strip->DrawList->VtxBuffer)if(v.col==nav_col) {
            outline_left=std::min(outline_left,v.pos.x);outline_right=std::max(outline_right,v.pos.x);
            outline_top=std::min(outline_top,v.pos.y);outline_bottom=std::max(outline_bottom,v.pos.y);
            ++outline_vertices;
        }
        float focused_left=focused_strip->Pos.x-focused_strip->Scroll.x+focused_layout.edge;
        for(int id:cockpit_tab_order) {
            if(id==focused_tab)break;
            focused_left+=focused_layout.widths[id]+focused_layout.gap;
        }
        assert(outline_vertices>0);
        if(!(outline_left>=focused_left-focused_layout.gap*.5f-2*scale && outline_right<=focused_left+focused_layout.widths[focused_tab]+focused_layout.gap*.5f+2*scale))
            std::fprintf(stderr,"focus geometry: %.0fx%.0f actual %.2f..%.2f expected %.2f..%.2f (gap %.2f strip %.2f scroll %.2f vertices %u NavID %08x expected %08x)\n",
                size.x,size.y,outline_left,outline_right,focused_left,focused_left+focused_layout.widths[focused_tab],focused_layout.gap,focused_strip->Pos.x,focused_strip->Scroll.x,outline_vertices,
                unsigned(GImGui->NavId),unsigned(ImHashStr("###cockpit-tab",0,focused_strip->GetID(focused_tab))));

        // Keep the focus outline clear of both adjacent frames even allowing
        // fractional-pixel rounding of the measured button positions.
        assert(outline_left>=focused_left-focused_layout.gap*.5f-2*scale);
        assert(outline_right<=focused_left+focused_layout.widths[focused_tab]+focused_layout.gap*.5f+2*scale);
        assert(outline_top>=focused_strip->InnerClipRect.Min.y-1 && outline_bottom<=focused_strip->InnerClipRect.Max.y+1);
    }
    ImGui::GetStyle().ScaleAllSizes(1.0f/base_scale);
    ImGui::GetStyle().FontScaleMain=1.0f;
    base_scale=1.0f;
    const wchar_t* wide_notice=L"Experimental ultrawide: restart the game to change aspect ratio. HUD and movies keep their original proportions.";
    if(language) assert(std::wcscmp(ps4rt_localize(languages[language],wide_notice),wide_notice));
    for(const auto size:{ImVec2(1600,450),ImVec2(1600,686)}) {
        const int output=Ps4RtOutput::Find(int(size.x),int(size.y));
        Ps4RtUltrawide::session_output=output;s.output_res=output;s.display_mode=Ps4RtGraphics::Windowed;
        s.output_aspect=Ps4RtOutput::Group(output);io.DisplaySize=size;
        for(int tab:{0,1,6,7,8}) {requested_tab=tab;frame();frame();assert(s.output_res==output);}
    }
    Ps4RtUltrawide::session_output=-1;s.output_res=3;s.output_aspect=Ps4RtOutput::All;
    io.DisplaySize=ImVec2(800,600);
    requested_tab=5;frame();frame();
    io.AddKeyEvent(ImGuiKey_E,true);frame();frame();assert(s.menu_tab==0);
    io.AddKeyEvent(ImGuiKey_E,false);frame();
    io.AddKeyEvent(ImGuiKey_Q,true);frame();frame();assert(s.menu_tab==5);
    io.AddKeyEvent(ImGuiKey_Q,false);frame();
    requested_tab=2;frame();frame();
    io.AddKeyEvent(ImGuiKey_E,true);frame();frame();assert(s.menu_tab==6);
    io.AddKeyEvent(ImGuiKey_E,false);frame();
    io.AddKeyEvent(ImGuiKey_E,true);frame();frame();assert(s.menu_tab==7);
    io.AddKeyEvent(ImGuiKey_E,false);frame();
    io.AddKeyEvent(ImGuiKey_E,true);frame();frame();assert(s.menu_tab==3);
    io.AddKeyEvent(ImGuiKey_E,false);frame();
    if(argc>2) {
        io.DisplaySize=ImVec2(1280,720);
        Ps4RtPng::Image logo;
        if(Ps4RtPng::LoadRgba("launcher/assets/star-ocean-logo.png",logo)) {
            menu_logo_texture=IM_NEW(ImTextureData)();menu_logo_texture->Create(ImTextureFormat_RGBA32,logo.width,logo.height);
            std::memcpy(menu_logo_texture->GetPixels(),logo.rgba.data(),logo.rgba.size());
            ImGui::RegisterUserTexture(menu_logo_texture);menu_logo_size=ImVec2(float(logo.width),float(logo.height));
        }
        for(int tab=0;tab<9;++tab) {requested_tab=tab;frame();frame();CaptureMenuDrawData(std::string(argv[2])+"-"+std::to_string(tab)+".bmp");}
        requested_tab=2;frame();frame();
        char result[64]{};assert(runtime_cheat_select(7,1,result,sizeof(result))==0);
        for(auto* window:GImGui->Windows)if(window->Active&&std::strstr(window->Name,"##live-controls"))ImGui::SetScrollY(window,window->ScrollMax.y);
        frame();frame();CaptureMenuDrawData(std::string(argv[2])+"-cheats-bottom.bmp");
        assert(runtime_cheat_set(7,0,result,sizeof(result))==0);
    }
    s.startup_anisotropy=4;
    Store(s.anisotropy,16,true);assert(s.anisotropy==16 && s.startup_anisotropy==4);
    SetOpen(false);Ps4RtSettings::Load();assert(s.anisotropy==16 && s.startup_anisotropy==16);
    SetOpen(true);
    s.upscaler=Ps4RtSettings::UpscalerOff;s.scene_preset=3;pending_scene_preset=4;
    s.native_render_height=1440;dirty=true;SetOpen(false);
    assert(s.scene_preset==3 && s.native_render_height==1440);
    Ps4RtSettings::Load();assert(s.scene_preset==3 && s.native_render_height==1440);
    SetOpen(true);s.upscaler=Ps4RtSettings::UpscalerFsr3;
    s.scene_preset=-1; pending_scene_preset=1;
    assert(s.scene_preset==-1); SetOpen(false); assert(s.scene_preset==1);
    SetOpen(true); assert(pending_scene_preset==1);
    for(const auto size:{ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600)}) {
        io.DisplaySize=size;cockpit_exit_confirmation=true;frame();frame();
        const auto* popup=ImGui::FindWindowByName("##so5-exit");assert(popup && popup->Active);
        assert(popup->Pos.x>=0 && popup->Pos.y>=0 && popup->Pos.x+popup->Size.x<=size.x+1 && popup->Pos.y+popup->Size.y<=size.y+1);
        assert(std::abs(popup->Pos.x+popup->Size.x*.5f-size.x*.5f)<2);
        assert(std::abs(popup->Pos.y+popup->Size.y*.5f-size.y*.5f)<2);
        cockpit_exit_confirmation=false;frame();frame();
    }
    cockpit_exit_confirmation=true;
    SDL_Event escape{};escape.type=SDL_EVENT_KEY_DOWN;escape.key.key=SDLK_ESCAPE;
    assert(HandleEvent(escape) && menu_open);
    cockpit_exit_confirmation=false;dirty=false;
    assert(HandleEvent(escape) && !menu_open);
    // Exercise the real compact selector through mouse, keyboard and controller navigation.
    for(const auto size:{ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600)}) {
        io.DisplaySize=size;int choice=0;ImVec2 minimum{},maximum{};
        const auto slider_frame=[&](bool focus=false) {
            io.DeltaTime=1.f/60;ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(20,20),ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(340,180),ImGuiCond_Always);
            ImGui::Begin("##cheat-slider-regression",nullptr,ImGuiWindowFlags_NoSavedSettings);
            if(focus)ImGui::SetKeyboardFocusHere();
            CheatValueSelector(choice,2,148,"×1.5");
            minimum=ImGui::GetItemRectMin();maximum=ImGui::GetItemRectMax();
            assert(maximum.x<=ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-6);
            assert(maximum.x-minimum.x<=148.1f&&maximum.y-minimum.y<34);
            ImGui::End();ImGui::Render();
        };
        slider_frame();slider_frame();
        io.AddMousePosEvent(maximum.x-3,(minimum.y+maximum.y)*.5f);
        io.AddMouseButtonEvent(0,true);slider_frame();slider_frame();assert(choice==1);
        io.AddMouseButtonEvent(0,false);slider_frame();slider_frame(true);slider_frame();
        io.AddKeyEvent(ImGuiKey_LeftArrow,true);slider_frame();slider_frame();assert(choice==0);
        io.AddKeyEvent(ImGuiKey_LeftArrow,false);slider_frame();
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight,true);slider_frame();slider_frame();assert(choice==1);
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight,false);slider_frame();
    }
    // Pending three-position movement control: x1 is genuinely off, then x1.5 and x2.
    // Run these interaction checks with the next authorized build.
    io.ClearEventsQueue();io.ClearInputKeys();io.ClearInputMouse();
    for(const auto size:{ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600)}) {
        io.DisplaySize=size;int position=0;ImVec2 minimum{},maximum{};
        const auto switch_frame=[&] {
            io.DeltaTime=1.f/60;ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(20,20),ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(340,180),ImGuiCond_Always);
            ImGui::Begin("##movement-three-position-regression",nullptr,ImGuiWindowFlags_NoSavedSettings);
            CheatMovementSwitch(position,148);
            minimum=ImGui::GetItemRectMin();maximum=ImGui::GetItemRectMax();
            assert(maximum.x<=ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-6);
            assert(maximum.x-minimum.x<=148.1f&&maximum.y-minimum.y<=31*base_scale);
            ImGui::End();ImGui::Render();
        };
        switch_frame();switch_frame();assert(position==0);
        for(int tick:{2,1,0}) {
            io.AddMousePosEvent(minimum.x+(maximum.x-minimum.x)*(tick+.5f)/3,(minimum.y+maximum.y)*.5f);
            io.AddMouseButtonEvent(0,true);switch_frame();
            io.AddMouseButtonEvent(0,false);switch_frame();switch_frame();assert(position==tick);
        }
        for(int next:{1,2}){
            io.AddKeyEvent(ImGuiKey_RightArrow,true);switch_frame();switch_frame();assert(position==next);
            io.AddKeyEvent(ImGuiKey_RightArrow,false);switch_frame();
        }
        for(int next:{1,0}){
            io.AddKeyEvent(ImGuiKey_GamepadDpadLeft,true);switch_frame();switch_frame();assert(position==next);
            io.AddKeyEvent(ImGuiKey_GamepadDpadLeft,false);switch_frame();
        }
    }
    // Developer-only synthetic completion state: the real journal read and
    // qualification recognize the isolated protected fixture, while an
    // identical 41/41 legacy count remains unqualified. Never player data.
    SetOpen(true);
    io.DisplaySize=ImVec2(1920,1080);
    ImGui::GetStyle().ScaleAllSizes(1.0f/base_scale);
    ImGui::GetStyle().FontScaleMain=1.0f;base_scale=1.0f;
    const auto completion_vertices=[] {
        unsigned count=0;
        for(const auto* list:ImGui::GetDrawData()->CmdLists)
            for(const auto& vertex:list->VtxBuffer)count+=vertex.col==IM_COL32(255,243,175,255);
        return count;
    };
    TrophyJournal unqualified_fixture{};
    for(int id=0;id<41;++id)std::memcpy(unqualified_fixture.legacy[id],"2026-12-31T23:00:00Z",21);
    assert(trophy_journal_publish(journal.c_str(),&unqualified_fixture)==TROPHY_FILE_SAVED);
    auto& completed_state=TrophyState(true);
    requested_tab=8;frame();frame();
    assert(completed_state.Total()==41 && !TrophyAllQualified() && completion_vertices()==0);
    TrophyJournal qualified_fixture{};
    for(int id=1;id<=40;++id)std::memcpy(id<=20?qualified_fixture.natural[id]:qualified_fixture.authorized[id],"2026-12-31T23:00:00Z",21);
    assert(trophy_journal_publish(journal.c_str(),&qualified_fixture)==TROPHY_FILE_SAVED);
    TrophyState(true);
    for(const auto size:{ImVec2(640,480),ImVec2(1920,1080)}) {
        io.DisplaySize=size;
        const float scale=std::max(size.y/1080.0f,.75f);
        ImGui::GetStyle().ScaleAllSizes(scale/base_scale);
        ImGui::GetStyle().FontScaleMain=scale;base_scale=scale;
        frame();frame();
        assert(completed_state.Total()==41 && TrophyAllQualified() && completion_vertices()>20 && completion_vertices()<=80);
        float left=FLT_MAX,right=-FLT_MAX;
        for(const auto* list:ImGui::GetDrawData()->CmdLists)
            for(const auto& v:list->VtxBuffer)if(v.col==IM_COL32(255,243,175,255)) {
                left=std::min(left,v.pos.x);right=std::max(right,v.pos.x);
            }
        const ImGuiWindow* controls=nullptr;
        for(const auto* child:GImGui->Windows)
            if(child->Active&&std::strstr(child->Name,"##live-controls")) {controls=child;break;}
        assert(controls);
        assert(left>controls->InnerRect.GetCenter().x);
        assert(right<=controls->InnerRect.Max.x-4*scale && right>=controls->InnerRect.Max.x-42*scale);
    }
    if(argc>2) {
        focus_fixture_tab=8;frame();focus_fixture_tab=-1;
        CaptureMenuDrawData(std::string(argv[2])+"-good-job-ingame-text.bmp");
        std::printf("Completion text: %s (%u glyph vertices)\n",completion_bold_font?"native bold font":"bold fallback",completion_vertices());
    }
    ImGui::DestroyContext();initialized=false;
    std::filesystem::remove(config);
    for(auto file:{journal,grant,pending,png})std::filesystem::remove(file);
    std::filesystem::remove(trophy_test);
    std::printf("PASS: native Cockpit nine tabs and trophy queue, three viewport sizes, input navigation and locale %d\n",language);
}

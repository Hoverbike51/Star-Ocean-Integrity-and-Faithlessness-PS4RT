// Local achievement browser and toast artwork, present thread only.
namespace TrophyUi = Ps4RtTrophyUi;

std::wstring TrophyEnv(const wchar_t* name) {
    const DWORD needed=GetEnvironmentVariableW(name,nullptr,0);
    if(!needed || needed>32700) return {};
    std::wstring value(needed,L'\0');
    const DWORD got=GetEnvironmentVariableW(name,value.data(),needed);
    if(!got || got>=needed)return {};
    value.resize(got);return value;
}
std::string TrophyUtf8(std::wstring_view text) {
    if(text.empty())return {};
    const int size=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    if(size<=0)return {};
    std::string result(size,'\0');
    if(WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),result.data(),size,nullptr,nullptr)!=size)return {};
    return result;
}
std::wstring TrophyWide(std::string_view text) {
    if(text.empty())return {};
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    if(size<=0)return {};
    std::wstring result(size,L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size)!=size)return {};
    return result;
}
const So5Achievements::Catalog& TrophyCatalog() {
    static const auto catalog=[] {
        const auto path=TrophyEnv(So5Achievements::CatalogEnvironment);
        auto source=So5Achievements::ReadCatalog(path);
        So5Achievements::Catalog result{};
        for(int id=0;id<TrophyUi::Count;++id) {
            const auto& fallback=So5Achievements::LocalTrophies[id];
            if(source && (*source)[id] && (*source)[id]->grade==fallback.grade && (*source)[id]->hidden==fallback.hidden) {
                result[id]=(*source)[id];
            } else {
                const bool french=MenuLanguage()==L"Fran\u00e7ais";
                result[id]=So5Achievements::Entry{fallback.grade,fallback.hidden,french?fallback.fr:fallback.en,
                    french?fallback.fr_condition:fallback.en_condition,{}};
            }
        }
        return result;
    }();
    return catalog;
}

struct TrophyProgress {
    std::array<std::array<char,21>,TrophyUi::Count> stamps{};
    std::array<bool,TrophyUi::Count> manual{}, imported{},legacy{};
    bool qualified=false;
    bool Unlocked(int id) const {return stamps[id][0] || manual[id];}
    unsigned Total() const {unsigned n=0;for(int id=0;id<TrophyUi::Count;++id)n+=Unlocked(id);return n;}
};
TrophyProgress& TrophyState(bool refresh=false) {
    static TrophyProgress state;
    static bool initial=true;
    static s64 next=0;
    const auto now=NowMs();
    if(initial || refresh || now>=next) {
        if(initial) {
            unsigned char manual[So5Achievements::Limit]{};
            if(trophy_manual_ids(TrophyEnv(L"SO5_TROPHY_MANUAL_IDS").c_str(),manual))
                for(int id=1;id<TrophyUi::Count;++id)state.manual[id]=manual[id]!=0;
            initial=false;
        }
        static const auto journal=TrophyEnv(So5Achievements::JournalEnvironment);
        TrophyJournal saved{};
        const auto a=trophy_journal_read(journal.c_str(),&saved,nullptr);
        // Missing files represent a fresh profile. Keep the last known state
        // on a transient read/validation error rather than showing false locks.
        if(a<=TROPHY_FILE_UNCHANGED) {
            char effective[So5Achievements::Limit][21]{};
            state.qualified=trophy_journal_qualified(&saved,effective,1)!=0;
            char portable[So5Achievements::Limit][21]{};
            const auto imported_status=trophy_file_read_env(L"SO5_TROPHY_PORTABLE_FILE",portable);
            for(int id=0;id<TrophyUi::Count;++id) {
                state.legacy[id]=saved.legacy[id][0]&&!saved.natural[id][0]&&!saved.authorized[id][0]&&(id!=0||!state.qualified);
                state.imported[id]=!effective[id][0] && imported_status<TROPHY_FILE_BUSY && portable[id][0];
                std::memcpy(state.stamps[id].data(),state.imported[id]?portable[id]:effective[id],21);
            }
        }
        next=now+750;
    }
    return state;
}

bool TrophyAllQualified(){return TrophyState().qualified;}

const std::wstring& TrophyPendingPath() {
    static const std::wstring path=TrophyEnv(L"SO5_TROPHY_PENDING_FILE");return path;
}
void QueuePendingTrophies() {
    const auto& path=TrophyPendingPath();
    if(path.empty()) {
        for(int id:TrophyUi::ParseIdList(TrophyUtf8(TrophyEnv(L"SO5_TROPHY_IMPORTED_IDS"))))queued_trophies.Push(id,true);
        return;
    }
    char pending[So5Achievements::Limit][21]{};
    if(trophy_file_read(path.c_str(),pending)!=TROPHY_FILE_UNCHANGED)return;
    const auto& state=TrophyState(true);
    // Non-Platinum trophies appear before the derived Platinum notification.
    for(int id=1;id<TrophyUi::Count;++id)if(pending[id][0]&&state.stamps[id][0])queued_trophies.Push(id,true);
    if(pending[0][0]&&state.stamps[0][0])queued_trophies.Push(0,true);
}
void AckTrophy(const TrophyUi::Event& event) {
    if(event.id<0||event.id>=TrophyUi::Count||!event.imported||TrophyPendingPath().empty())return;
    unsigned char remove[So5Achievements::Limit]{};remove[event.id]=1;
    const auto status=trophy_file_remove(TrophyPendingPath().c_str(),remove);
    if(status>=TROPHY_FILE_BUSY)std::fprintf(stderr,"Overlay: could not acknowledge completed achievement notice (%d); it remains pending for the next run.\n",int(status));
}

struct TrophyTexture {
    ImTextureData* texture=nullptr;
    ImVec2 dimensions{};
    bool attempted=false;
};
std::array<TrophyTexture,TrophyUi::Count> trophy_art_color{},trophy_art_gray{};
std::array<TrophyTexture,5> trophy_grade_art{};

void LoadTrophyTexture(TrophyTexture& target,const std::filesystem::path& path,bool gray=false) {
    if(target.attempted)return;
    target.attempted=true;
    if(path.empty())return;
    std::error_code ec;
    if(!std::filesystem::is_regular_file(path,ec)||ec)return;
    const auto length=std::filesystem::file_size(path,ec);
    if(ec||length<33||length>8*1024*1024)return;
    std::ifstream input(path,std::ios::binary);
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    if(!input.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size())))return;
    constexpr unsigned char sig[]={137,80,78,71,13,10,26,10};
    if(std::memcmp(bytes.data(),sig,sizeof(sig))||std::memcmp(bytes.data()+12,"IHDR",4))return;
    const auto be=[&](size_t o){return (uint32_t(bytes[o])<<24)|(uint32_t(bytes[o+1])<<16)|(uint32_t(bytes[o+2])<<8)|bytes[o+3];};
    const auto width=be(16),height=be(20);
    if(!width||!height||width>2048||height>2048)return;
    Ps4RtPng::Image decoded;
    if(!Ps4RtPng::DecodeRgba(bytes.data(),bytes.size(),decoded)||decoded.width!=int(width)||decoded.height!=int(height))return;
    // Bounded retained GPU thumbnails, even if a high-resolution pack was selected.
    const float ratio=std::min(1.f,128.f/float(std::max(width,height)));
    const int w=std::max(1,int(width*ratio+.5f)),h=std::max(1,int(height*ratio+.5f));
    target.texture=IM_NEW(ImTextureData)();target.texture->Create(ImTextureFormat_RGBA32,w,h);
    auto* out=static_cast<unsigned char*>(target.texture->GetPixels());
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        const size_t src=(size_t(y)*height/h*width+size_t(x)*width/w)*4;
        const size_t dest=(size_t(y)*w+x)*4;
        std::memcpy(out+dest,decoded.rgba.data()+src,4);
        if(gray) {
            const auto lum=static_cast<unsigned char>((77u*out[dest]+150u*out[dest+1]+29u*out[dest+2])/256u);
            out[dest]=out[dest+1]=out[dest+2]=lum;
        }
    }
    ImGui::RegisterUserTexture(target.texture);
    target.dimensions={float(w),float(h)};
}
TrophyUi::Style TrophyStyle() {
    static const auto style=TrophyEnv(L"SO5_TROPHY_STYLE");
    return style==L"legacy"?TrophyUi::Style::Legacy:(style==L"modern" || style==L"2023")?TrophyUi::Style::Modern:TrophyUi::Style::Generic;
}
TrophyTexture* GradeTexture(char grade,bool hidden) {
    if(TrophyStyle()==TrophyUi::Style::Generic)return nullptr;
    static const std::filesystem::path folder(TrophyEnv(L"SO5_TROPHY_GRADE_DIR"));
    if(folder.empty())return nullptr;
    const int index=hidden?4:TrophyUi::GradeIndex(grade);
    static constexpr wchar_t const* names[]={L"platinum.png",L"gold.png",L"silver.png",L"bronze.png",L"hidden.png"};
    auto& result=trophy_grade_art[index];
    LoadTrophyTexture(result,folder/names[index]);
    return result.texture?&result:nullptr;
}
ImVec4 TrophyGradeColor(char grade,bool concealed=false) {
    if(concealed)return {.38f,.43f,.48f,1.f};
    switch(grade) {case 'P':return {.61f,.84f,1,1};case 'G':return {.98f,.76f,.28f,1};case 'S':return {.76f,.83f,.89f,1};default:return {.85f,.52f,.33f,1};}
}
void DrawGenericTrophy(ImVec2 p,float size,char grade,bool concealed=false) {
    auto* draw=ImGui::GetWindowDrawList();
    const auto tint=ImGui::GetColorU32(TrophyGradeColor(grade,concealed));
    const auto v=[&](float x,float y){return ImVec2(p.x+x*size,p.y+y*size);};
    const float stroke=std::max(1.0f,size*.055f);
    draw->AddRectFilled(v(.27f,.16f),v(.73f,.48f),tint,size*.045f);
    const ImVec2 bowl[]={v(.27f,.43f),v(.73f,.43f),v(.62f,.60f),v(.38f,.60f)};
    draw->AddConvexPolyFilled(bowl,4,tint);
    draw->AddRect(v(.12f,.21f),v(.32f,.48f),tint,size*.08f,0,stroke);
    draw->AddRect(v(.68f,.21f),v(.88f,.48f),tint,size*.08f,0,stroke);
    draw->AddRectFilled(v(.46f,.58f),v(.54f,.79f),tint,size*.02f);
    draw->AddRectFilled(v(.32f,.77f),v(.68f,.86f),tint,size*.03f);
    if(grade=='P'&&!concealed)draw->AddCircleFilled(v(.50f,.32f),size*.075f,ImGui::GetColorU32(ImVec4(.15f,.40f,.72f,1)));
}
void DrawTrophyLock(ImVec2 p,float size) {
    auto* draw=ImGui::GetWindowDrawList();const auto tint=ImGui::GetColorU32(ImVec4(.61f,.70f,.77f,1));
    const auto v=[&](float x,float y){return ImVec2(p.x+x*size,p.y+y*size);};
    draw->AddRect(v(.31f,.14f),v(.69f,.62f),tint,size*.13f,0,std::max(1.f,.06f*size));
    draw->AddRectFilled(v(.22f,.43f),v(.78f,.84f),tint,size*.06f);
    draw->AddCircleFilled(v(.50f,.61f),size*.055f,ImGui::GetColorU32(ImVec4(.09f,.18f,.24f,1)));
    draw->AddRectFilled(v(.48f,.61f),v(.52f,.71f),ImGui::GetColorU32(ImVec4(.09f,.18f,.24f,1)));
}
void DrawTrophyTexture(const TrophyTexture& texture,ImVec2 pos,float size) {
    const float factor=size/std::max(texture.dimensions.x,texture.dimensions.y);
    const ImVec2 dims(texture.dimensions.x*factor,texture.dimensions.y*factor);
    const ImVec2 p(pos.x+(size-dims.x)*.5f,pos.y+(size-dims.y)*.5f);
    ImGui::GetWindowDrawList()->AddImage(texture.texture->GetTexRef(),p,{p.x+dims.x,p.y+dims.y},
        {0,0},{1,1},ImGui::GetColorU32(ImVec4(1,1,1,1)));
}
void TrophyGradeIcon(char grade,bool concealed,float size) {
    const ImVec2 p=ImGui::GetCursorScreenPos();
    if(ImGui::IsRectVisible({size,size})) {
        if(auto* texture=GradeTexture(grade,concealed))DrawTrophyTexture(*texture,p,size);
        else DrawGenericTrophy(p,size,grade,concealed);
    }
    ImGui::Dummy({size,size});
}
void TrophyIllustration(int id,const So5Achievements::Entry& entry,bool unlocked,float size) {
    const ImVec2 p=ImGui::GetCursorScreenPos();
    if(ImGui::IsRectVisible({size,size})) {
        if(entry.hidden&&!unlocked)DrawTrophyLock(p,size);
        else {
            auto& tex=unlocked?trophy_art_color[id]:trophy_art_gray[id];
            LoadTrophyTexture(tex,entry.icon,!unlocked);
            if(tex.texture)DrawTrophyTexture(tex,p,size);
            else DrawGenericTrophy(p,size,entry.grade,!unlocked);
        }
    }
    ImGui::Dummy({size,size});
}

void PlayActiveTrophySound(bool platinum) {
    const auto theme=TrophyStyle();
    menu_sounds.PlayTrophy(theme==TrophyUi::Style::Legacy?0:theme==TrophyUi::Style::Modern?2:-1,
                           platinum,Ps4RtSettings::Get().trophy_volume_percent.load());
}
void TrophyVolumeControl() {
    auto& settings=Ps4RtSettings::Get();
    int volume=settings.trophy_volume_percent.load();
    ImGui::TextUnformatted(Tr(L"Trophy volume",L"Volume des troph\u00e9es"));
    const char* test=Tr(L"Test sound",L"Tester le son");
    const auto& style=ImGui::GetStyle();
    const float button=ImGui::CalcTextSize(test).x+style.FramePadding.x*2.f;
    const float width=ImGui::GetContentRegionAvail().x;
    const bool same_line=width>=button+style.ItemSpacing.x+180.f*base_scale;
    ImGui::SetNextItemWidth(std::max(1.f,std::min(300.f*base_scale,
                          same_line?width-button-style.ItemSpacing.x:width)));
    if(ImGui::SliderInt("##trophy-volume",&volume,0,200,"%d%%",ImGuiSliderFlags_AlwaysClamp)) {
        settings.trophy_volume_percent=volume;
        dirty=true;
    }
    if(same_line)ImGui::SameLine();
    if(ImGui::Button(test))PlayActiveTrophySound(false);
    ImGui::Separator();
}
#include "ps4rt_completion_text.inc"
void AchievementsTab() {
    TrophyVolumeControl();
    const auto& catalog=TrophyCatalog();const auto& progress=TrophyState();
    ImGui::TextColored({.3f,.85f,1,1},"%s",Tr(L"LOCAL PROGRESS",L"PROGRESSION LOCALE"));
    ImGui::Text("%u / %d",progress.Total(),TrophyUi::Count);
    ImGui::ProgressBar(float(progress.Total())/TrophyUi::Count,{-FLT_MIN,0},"");
    if(TrophyAllQualified())TrophyCompletionText();
    static int ordering=0;
    const char* labels[]={Tr(L"PSN order",L"Ordre PSN"),Tr(L"Grade order",L"Par grade")};
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x,240.f*base_scale));
    ImGui::Combo("##trophy-order",&ordering,labels,2);
    static std::array<int,TrophyUi::Count> ids{};static int previous=-1;
    if(previous!=ordering) {
        for(int id=0;id<TrophyUi::Count;++id)ids[id]=id;
        if(ordering) {
            auto locale=So5Achievements::TrophyLocale(MenuLanguage());
            if(locale==L"en")locale=L"en-US";
            if(locale==L"pt")locale=L"pt-PT";
            if(locale==L"zh-hans")locale=L"zh-CN";
            if(locale==L"zh-hant")locale=L"zh-TW";
            std::array<std::wstring,TrophyUi::Count> names{};
            for(int id:ids)names[id]=TrophyWide(catalog[id]->name);
            std::stable_sort(ids.begin(),ids.end(),[&](int a,int b){
                const int ag=TrophyUi::GradeIndex(catalog[a]->grade),bg=TrophyUi::GradeIndex(catalog[b]->grade);
                if(ag!=bg)return ag<bg;
                const int cmp=CompareStringEx(locale.c_str(),NORM_IGNORECASE,names[a].c_str(),-1,names[b].c_str(),-1,nullptr,nullptr,0);
                return cmp?cmp==CSTR_LESS_THAN:catalog[a]->name<catalog[b]->name;
            });
        }
        previous=ordering;
    }
    const float icon=std::clamp(ImGui::GetContentRegionAvail().x*.12f,34.f*base_scale,56.f*base_scale);
    const float grade=icon*.70f;
    for(int id:ids) {
        const auto& entry=*catalog[id];const bool unlocked=progress.Unlocked(id),concealed=entry.hidden&&!unlocked;
        ImGui::PushID(id);ImGui::Separator();
        ImGui::BeginGroup();TrophyIllustration(id,entry,unlocked,icon);
        ImGui::SameLine(0,4*base_scale);TrophyGradeIcon(entry.grade,concealed,grade);ImGui::EndGroup();
        ImGui::SameLine();ImGui::BeginGroup();
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(concealed?Tr(L"Hidden achievement",L"Succ\u00e8s cach\u00e9"):entry.name.c_str());
        if(!concealed&&!entry.description.empty())ImGui::TextDisabled("%s",entry.description.c_str());
        if(unlocked)ImGui::TextColored({.35f,.86f,1,1},"%s",Tr(L"Unlocked",L"D\u00e9bloqu\u00e9"));
        else ImGui::TextDisabled("%s",Tr(L"Locked",L"Verrouill\u00e9"));
        if(unlocked&&progress.stamps[id][0])ImGui::TextDisabled("%s",progress.stamps[id].data());
        if(progress.imported[id])ImGui::TextDisabled("%s",Tr(L"Imported backup",L"Sauvegarde importée"));
        else if(progress.legacy[id])ImGui::TextDisabled("%s",Tr(L"Legacy (unverified)",L"Ancien (non vérifié)"));
        ImGui::PopTextWrapPos();ImGui::EndGroup();ImGui::PopID();
    }
    ImGui::Dummy({1,16*base_scale});
}

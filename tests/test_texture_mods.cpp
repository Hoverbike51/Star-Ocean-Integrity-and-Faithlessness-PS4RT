// SPDX-License-Identifier: GPL-2.0-or-later
#include "../gpu/shim/so5_texture_mods.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>
namespace M=So5TextureMods;
namespace fs=std::filesystem;
static void check(bool value) { if(!value) throw std::runtime_error("mods test assertion"); }
int main() {
    const auto temp=fs::temp_directory_path()/("so5-mod-check-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(temp))return 2;
    struct Cleanup {fs::path path;~Cleanup(){std::error_code e;fs::remove_all(path,e);} } cleanup{temp};
    const auto root=temp/"Mods";
    check(M::Scan(root).packs.empty() && M::EnsureDirectory(root));
    auto png=[&](const fs::path& dir, const char* name, bool compatible=true) {
        fs::create_directories(dir);
        unsigned char header[33]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,4,0,0,0,8,0,8,6};
        if(std::string_view(name)=="MinimapParts.aif.png") { header[22]=2; }
        if(!compatible)header[22]=4;
        std::ofstream out(dir/name,std::ios::binary);
        out.write(reinterpret_cast<const char*>(header),sizeof(header));
    };
    png(root/"B Lower"/"Textures","NowLoading.aif.png");
    png(root/"A First"/"Textures","NOWLOADING.AIF.PNG");
    png(root/"A First"/"Textures","NoSuchAsset.aif.png");
    png(root/"C Invalid"/"Textures","NowLoading.aif.png",false);
    auto s=M::Scan(root);
    check(s.packs.size()==3 && s.packs[0].invalid==1 && s.packs[2].invalid==1);
    check(!s.packs[0].enabled && M::Active(s).empty());
    check(!M::Toggle(root,"../invalid",true));
    check(M::Toggle(root,"B Lower",true) && M::Toggle(root,"A First",true));
    s=M::Scan(root);
    auto active=M::Active(s);
    check(s.packs[0].enabled && s.packs[1].enabled && s.packs[1].conflicts==1);
    check(active.size()==1 && active[0].file.parent_path().parent_path().filename()=="A First");
    check(M::Toggle(root,"A First",false));
    active=M::Active(M::Scan(root));
    check(active.size()==1 && active[0].file.parent_path().parent_path().filename()=="B Lower");
    check(M::Toggle(root,"B Lower",false) && M::Active(M::Scan(root)).empty());
    check(fs::is_regular_file(root/"A First"/"Textures"/"NOWLOADING.AIF.PNG"));
    const auto hd=root/"HUD HD";
    png(hd/"Textures","NowLoading.aif.png");
    png(hd/"_Shared"/"Textures","NowLoading.aif.png");
    png(hd/"_Shared"/"Textures","MinimapParts.aif.png");
    png(hd/"English"/"Textures","NowLoading.aif.png");
    png(hd/"French"/"Textures","NowLoading.aif.png",false);
    png(hd/"French"/"Textures","NoSuchAsset.aif.png");
    png(hd/"Spanish"/"Textures","NowLoading.aif.png");
    check(M::Toggle(root,"HUD HD",true));
    auto verify=[&](int lang, const char* layer, std::size_t skipped) {
        const auto snap=M::Scan(root,lang);
        const auto pack=std::find_if(snap.packs.begin(),snap.packs.end(),[](const auto& p){return p.name=="HUD HD";});
        check(pack!=snap.packs.end() && pack->enabled && pack->invalid==skipped && pack->conflicts==0);
        const auto items=M::Active(snap);
        check(items.size()==2 && items[0].file.parent_path().parent_path().filename()=="_Shared");
        check(items[1].file==hd/layer/"Textures"/"NowLoading.aif.png");
        check(M::PlainTexturePath(root,items[1].file) && !M::PlainTexturePath(root/"Other",items[1].file));
    };
    verify(1,"English",0);
    verify(2,"_Shared",2);
    png(hd/"French"/"Textures","NowLoading.aif.png");
    verify(2,"French",1);
    verify(3,"Spanish",0);
    verify(4,"_Shared",0);
    verify(99,"_Shared",0);
    check(M::Toggle(root,"HUD HD",false) && M::Active(M::Scan(root,2)).empty());
    std::puts("Mods: legacy layout, language overrides, shared fallback and conflicts verified.");
}

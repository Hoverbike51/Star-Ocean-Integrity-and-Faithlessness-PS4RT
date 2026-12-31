#include "../gpu/shim/so5_achievements.h"
#include "../gpu/shim/so5_local_trophies.h"
#include <cassert>
#include <chrono>
#include <iostream>

int main() {
    namespace fs=std::filesystem;
    using namespace So5Achievements;
    const auto path=fs::temp_directory_path()/("so5-achievements-test-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(path));
    const auto catalog=path/CatalogName;
    const auto write=[&](std::string_view contents) {
        std::ofstream out(catalog,std::ios::binary);
        assert(out.write(contents.data(),std::streamsize(contents.size())));
    };
    assert(!ReadCatalog(catalog));
    assert(Directory(path,L"../../bad").empty());
    assert(Directory(path,L"CUSA03219")==path/L"achievements/CUSA03219");
    const std::string root="PS4RT-TROPHIES\t1\r\nS\t0\tNPWR01234_00\tFixture\t\r\n";
    const std::string hidden="T\t0\t7\tS\t-1\t0\t1\tSecret\tDescription\r\n";
    write(root+hidden+"S\t1\tNPWR01235_00\tOther set\t\r\nT\t1\t7\tB\t-1\t0\t0\tOther\t\r\n");
    const auto parsed=ReadCatalog(catalog);
    assert(parsed && (*parsed)[7] && (*parsed)[7]->hidden && (*parsed)[7]->grade=='S');
    assert((*parsed)[7]->icon==path/"NPWR01234_00/007.png");
    assert((*parsed)[7]->name=="Secret" && !(*parsed)[6]);
    write(root+hidden+hidden);
    assert(!ReadCatalog(catalog));
    write("PS4RT-TROPHIES\t1\nS\t0\t../../escape\tFixture\t\n"+hidden);
    assert(!ReadCatalog(catalog));
    write(root+"T\t0\t128\tS\t-1\t0\t1\tSecret\tDescription\n");
    assert(!ReadCatalog(catalog));
    // TRP v3 parser checks a synthetic unencrypted PNG directory. Encrypted entries are rejected.
    std::vector<unsigned char> trp(96+41*64+41*33);
    const auto put=[&](size_t o,size_t n,uint64_t v) {
        while(n){trp[o+--n]=static_cast<unsigned char>(v&255);v>>=8;}
    };
    put(0,4,0xdca24d00);put(4,4,3);put(8,8,trp.size());put(16,4,41);put(20,4,64);
    const unsigned char sig[]={137,80,78,71,13,10,26,10};
    for(size_t id=0;id<41;++id) {
        const auto row=96+id*64,offset=96+41*64+id*33;
        auto name=std::string("TROP000.PNG");
        name[5]=char('0'+id/10);name[6]=char('0'+id%10);
        std::memcpy(trp.data()+row,name.data(),name.size());
        put(row+32,8,offset);put(row+40,8,33);
        std::memcpy(trp.data()+offset,sig,8);
        std::memcpy(trp.data()+offset+12,"IHDR",4);
        put(offset+16,4,240);put(offset+20,4,240);
    }
    const auto parsed_trp=TrpPngs(trp);
    assert(parsed_trp && (*parsed_trp)[40].size==33);
    put(96+48,4,3);assert(!TrpPngs(trp));put(96+48,4,0);
    put(96+32,8,trp.size()+1);assert(!TrpPngs(trp));put(96+32,8,96+41*64);
    put(96+64+32,8,96+41*64);assert(!TrpPngs(trp));put(96+64+32,8,96+41*64+33);
    assert(TrpPngs(trp));trp.pop_back();assert(!TrpPngs(trp));
    // A TRP discovered in the game directory is not extraction permission.
    trp.push_back(0);assert(TrpPngs(trp));
    const auto selected=path/"trophy00.trp";
    {std::ofstream out(selected,std::ios::binary);assert(out.write(reinterpret_cast<const char*>(trp.data()),std::streamsize(trp.size())));}
    const auto game=Directory(path,L"CUSA03219"), shared=SharedDirectory(game);
    const auto images=shared/"NPWR09715_00";
    assert(ResolveLocalCatalog(game,selected,L"CUSA03219",false)==game/CatalogName);
    assert(ResolveLocalCatalog(game,L"CUSA03219",L"English")==game/CatalogName);
    assert(!fs::exists(game) && !fs::exists(shared));
    // An already installed metadata catalogue is readable without its artwork.
    assert(fs::create_directories(shared));
    const auto english=shared/L"catalog-en.tsv";
    assert(WriteFallbackCatalog(english,false));
    const auto metadata=ResolveLocalCatalog(game,selected,L"CUSA03219",false);
    assert(metadata==english && LocalMetadataValid(metadata));
    assert(!fs::exists(images) && !fs::exists(shared/L"official-catalog-fr.tsv"));
    // Only the explicit action creates illustrations, then all 41 are reusable.
    assert(PrepareSharedCatalog(game,selected,L"CUSA03219"));
    assert(SharedCatalogValid(english));
    const auto installed=ResolveLocalCatalog(game,L"CUSA03219",L"English");
    assert(installed==english && fs::is_regular_file(images/"000.png"));
    assert(ResolveLocalCatalog(Directory(path,L"CUSA03246"),selected,L"CUSA03246",false)==installed);
    // Changed source and missing installed artwork must not trigger re-extraction.
    assert(fs::remove(images/"040.png"));
    assert(ResolveLocalCatalog(game,selected,L"CUSA03219",false)==english);
    assert(!fs::exists(images/"040.png"));
    assert(PrepareSharedCatalog(game,selected,L"CUSA03219"));
    assert(SharedCatalogValid(english));
    // Cleanup only paths within the unique synthetic fixture.
    assert(fs::remove_all(path/"achievements")>0);
    assert(fs::remove(selected));
    unsigned bronze=0,silver=0,gold=0,platinum=0,hidden_count=0;
    for(const auto& t:LocalTrophies) {
        bronze+=t.grade=='B';silver+=t.grade=='S';gold+=t.grade=='G';platinum+=t.grade=='P';hidden_count+=t.hidden;
    }
    assert(bronze==22 && silver==16 && gold==2 && platinum==1 && hidden_count==25);
    assert(fs::remove(catalog));
    assert(fs::remove(path));
    std::cout<<"Achievement catalogue: Linux layout, hidden flags, title separation and invalid input passed\n";
}

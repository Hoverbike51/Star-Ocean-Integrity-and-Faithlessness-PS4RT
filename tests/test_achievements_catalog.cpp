#include "../gpu/shim/so5_achievements.h"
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
    assert(fs::remove(catalog));
    assert(fs::remove(path));
    std::cout<<"Achievement catalogue: Linux layout, hidden flags, title separation and invalid input passed\n";
}

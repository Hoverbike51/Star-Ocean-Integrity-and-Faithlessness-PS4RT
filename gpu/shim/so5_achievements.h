// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace So5Achievements {
inline constexpr int Limit=128;
inline constexpr auto JournalEnvironment=L"SO5_ACHIEVEMENTS_FILE";
inline constexpr auto CatalogEnvironment=L"SO5_ACHIEVEMENTS_CATALOG";
inline constexpr auto JournalName=L"unlocked.json";
inline constexpr auto CatalogName=L"catalog.tsv";

inline std::filesystem::path Directory(const std::filesystem::path& user,std::wstring_view title) {
    if(title.size()!=9 || !title.starts_with(L"CUSA") ||
       !std::all_of(title.begin()+4,title.end(),[](wchar_t c){return c>=L'0' && c<=L'9';})) return {};
    return user/L"achievements"/title;
}

struct Entry {
    char grade{};
    bool hidden{};
    std::string name, description;
    std::filesystem::path icon;
};
using Catalog=std::array<std::optional<Entry>,Limit>;

inline int Number(std::string_view field) {
    int number=-1;
    const auto [end,error]=std::from_chars(field.data(),field.data()+field.size(),number);
    return error==std::errc{} && end==field.data()+field.size() ? number : -1;
}

// Accept the Linux v1 catalog's already exported label-zero set. At present
// the Windows journal is keyed by ID alone, so sets must never be merged.
inline std::optional<Catalog> ReadCatalog(const std::filesystem::path& path) {
    std::error_code error;
    const auto size=std::filesystem::file_size(path,error);
    if(error || size>1024*1024) return std::nullopt;
    std::ifstream in(path,std::ios::binary);
    std::string line, identity;
    auto read_line=[&] {
        if(!std::getline(in,line))return false;
        if(!line.empty() && line.back()=='\r')line.pop_back();
        return true;
    };
    if(!read_line() || (line!="PS4RT-TROPHIES\t1" && line!="\xef\xbb\xbfPS4RT-TROPHIES\t1"))
        return std::nullopt;
    Catalog result;
    unsigned count=0;
    while(read_line()) {
        if(line.empty())continue;
        if(line.size()>4096 || line.find('\0')!=std::string::npos)return std::nullopt;
        std::array<std::string_view,9> fields{};
        std::string_view rest=line;
        size_t used=0;
        while(true) {
            if(used==fields.size())return std::nullopt;
            const auto tab=rest.find('\t');
            fields[used++]=rest.substr(0,tab);
            if(tab==rest.npos)break;
            rest.remove_prefix(tab+1);
        }
        if(used<2)return std::nullopt;
        const int label=Number(fields[1]);
        if(label<0)return std::nullopt;
        if(label!=0)continue;
        if(fields[0]=="S" && used==5 && identity.empty()) {
            const auto set=fields[2];
            if(set.size()!=12 || !set.starts_with("NPWR") || set[9]!='_')return std::nullopt;
            for(size_t i=4;i<set.size();++i)
                if(i!=9 && (set[i]<'0' || set[i]>'9'))return std::nullopt;
            identity=set;
        } else if(fields[0]=="T" && used==9 && !identity.empty()) {
            const int id=Number(fields[2]), hidden=Number(fields[6]);
            if(id<0 || id>=Limit || result[id] || fields[3].size()!=1 ||
               std::string_view("PGSB").find(fields[3][0])==std::string_view::npos ||
               (hidden!=0 && hidden!=1) || fields[7].empty())return std::nullopt;
            std::string file="000.png";
            file[0]=char('0'+id/100);
            file[1]=char('0'+id/10%10);
            file[2]=char('0'+id%10);
            result[id]=Entry{fields[3][0],hidden!=0,std::string(fields[7]),std::string(fields[8]),
                             path.parent_path()/identity/file};
            ++count;
        } else return std::nullopt;
    }
    if(in.bad() || !count)return std::nullopt;
    return result;
}
}

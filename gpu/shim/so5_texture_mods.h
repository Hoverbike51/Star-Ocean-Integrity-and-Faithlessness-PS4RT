// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace So5TextureMods {
namespace fs = std::filesystem;
inline constexpr std::size_t MaxPacks = 128, MaxFiles = 1024;
inline constexpr std::uint64_t MaxFileBytes = 64ull << 20;
inline constexpr std::uint32_t MaxSide = 4096;
struct Signature {
    std::string_view name;
    std::uint32_t width, height, size;
    std::uint64_t quick, full;
};
inline constexpr Signature Catalog[] = {
#include "so5_texture_catalog.inc"
};
inline auto FirstSignature(std::string_view name) {
    return std::lower_bound(std::begin(Catalog), std::end(Catalog), name,
        [](const Signature& s, std::string_view n) { return s.name < n; });
}
inline fs::path RuntimeRoot() {
#ifdef _WIN32
    std::wstring value(32768, L'\0');
    const auto n = GetEnvironmentVariableW(L"SO5_MODS_ROOT", value.data(), DWORD(value.size()));
    if (n && n < value.size()) {
        value.resize(n);
        fs::path path(value);
        if (path.is_absolute()) return path;
    }
#endif
    std::error_code ec;
    auto cwd = fs::current_path(ec);
    return ec ? fs::path{} : cwd / "Mods";
}
// Same PS4 game-language codes as the launcher and SystemService.
inline constexpr std::array<const char*, 6> LanguageFolders{
    "Japanese", "English", "French", "Spanish", "German", "Italian"};
inline const char* LanguageFolder(int code) {
    return code >= 0 && code < static_cast<int>(LanguageFolders.size()) ? LanguageFolders[code] : nullptr;
}
inline int RuntimeLanguage() {
    const char* value = std::getenv("PS4RT_LANGUAGE");
    if (!value || !*value) return 1; // English, as in SystemService.
    if (*value >= '0' && *value <= '9' && !value[1]) return *value - '0';
    return -1; // Unknown language: shared textures only.
}
inline bool Plain(const fs::path& path, bool directory) {
    if (path.empty()) return false;
#ifdef _WIN32
    const auto attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) &&
        ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0) == directory;
#else
    std::error_code ec;
    auto stat = fs::symlink_status(path, ec);
    return !ec && (directory ? fs::is_directory(stat) : fs::is_regular_file(stat));
#endif
}
inline bool PlainTexturePath(const fs::path& root, const fs::path& file) {
    if (root.empty() || !Plain(root,true)) return false;
    auto dir = file.parent_path();
    // root/Pack/Textures or root/Pack/Language/Textures.
    for (int level=0; level<3; ++level) {
        if (dir==root) return Plain(file,false);
        if (!Plain(dir,true)) return false;
        dir=dir.parent_path();
    }
    return dir==root && Plain(file,false);
}
inline bool EnsureDirectory(const fs::path& path) {
    if (Plain(path, true)) return true;
    std::error_code ec;
    fs::create_directory(path, ec);
    return !ec && Plain(path, true);
}
inline std::string Utf8(const fs::path& p) {
    auto u = p.u8string();
    return {u.begin(), u.end()};
}
inline std::string LowerAscii(std::string value) {
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}
struct PngSize { std::uint32_t width{}, height{}; };
inline PngSize ReadPngHeader(const unsigned char* b, std::size_t n) {
    static constexpr unsigned char must[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    if (n < 33 || !std::equal(std::begin(must), std::end(must), b) ||
        b[24]!=8 || b[25]!=6 || b[26]!=0 || b[27]!=0 || b[28]!=0) return {};
    auto u32 = [&](int off) {
        return (std::uint32_t(b[off]) << 24) | (std::uint32_t(b[off+1]) << 16) |
               (std::uint32_t(b[off+2]) << 8) | b[off+3];
    };
    auto w=u32(16), h=u32(20);
    return w && h && w<=MaxSide && h<=MaxSide ? PngSize{w,h} : PngSize{};
}
inline PngSize Probe(const fs::path& path) {
    std::error_code ec;
    if (!Plain(path, false) || fs::file_size(path,ec)>MaxFileBytes || ec) return {};
    std::ifstream in(path,std::ios::binary);
    unsigned char hdr[33];
    if (!in.read(reinterpret_cast<char*>(hdr),sizeof(hdr))) return {};
    return ReadPngHeader(hdr,sizeof(hdr));
}
struct Texture { std::string name; fs::path file; PngSize pixels; };
struct Pack {
    fs::path name;
    bool enabled{};
    std::size_t invalid{}, conflicts{};
    std::vector<Texture> textures;
};
struct Snapshot {
    std::vector<Pack> packs;
    bool truncated{};
};
inline fs::path StateDir(const fs::path& root) { return root.parent_path()/".so5-mod-state"; }
inline bool Toggle(const fs::path& root, const fs::path& name, bool enabled) {
    if (name.empty() || name!=name.filename() || name=="." || name==".." ||
        !Plain(root,true) || !Plain(root/name,true)) return false;
    const auto state=StateDir(root);
    if (!enabled && !Plain(state,true)) {
        std::error_code ec;
        return !fs::exists(fs::symlink_status(state,ec)) && (!ec || ec==std::errc::no_such_file_or_directory);
    }
    if (!EnsureDirectory(state)) return false;
    const auto file=state/name;
    if (enabled) {
#ifdef _WIN32
        if (Plain(file,false)) return true;
        const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
            nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
#else
        if (fs::exists(fs::symlink_status(file))) return Plain(file,false);
        return bool(std::ofstream(file,std::ios::binary));
#endif
    }
    if (!Plain(file,false)) {
        std::error_code ec;
        return !fs::exists(fs::symlink_status(file,ec)) && (!ec || ec==std::errc::no_such_file_or_directory);
    }
    std::error_code ec;
    fs::remove(file,ec);
    return !ec;
}
inline Snapshot Scan(const fs::path& root, int language = RuntimeLanguage()) {
    Snapshot out;
    if (!Plain(root,true)) return out;
    const auto state=StateDir(root);
    const bool state_ok=Plain(state,true);
    std::vector<fs::path> names;
    std::error_code ec;
    for (fs::directory_iterator it(root,ec), end; !ec && it!=end; it.increment(ec)) {
        if (!Plain(it->path(),true)) continue;
        const auto n=it->path().filename();
        if (Utf8(n).starts_with(".")) continue;
        names.push_back(n);
        if (names.size()>2048) {out.truncated=true;break;}
    }
    std::sort(names.begin(),names.end(),[](const auto& a,const auto& b){
        return LowerAscii(Utf8(a))<LowerAscii(Utf8(b));
    });
    if (names.size()>MaxPacks) {names.resize(MaxPacks);out.truncated=true;}
    std::map<std::string,std::size_t> winners;
    for (const auto& name:names) {
        Pack pack;pack.name=name;pack.enabled=state_ok && Plain(state/name,false);
        const auto pack_root = root/name;
        std::map<std::string,Texture> selected;
        const auto read_layer = [&](const fs::path& layer) {
            const auto dir=layer/"Textures";
            if (!Plain(layer,true) || !Plain(dir,true)) return;
            std::map<std::string,std::vector<Texture>> candidates;
            std::error_code scan_error;
            std::size_t checked=0;
            for (fs::directory_iterator it(dir,scan_error), end; !scan_error && it!=end; it.increment(scan_error)) {
                if (++checked>MaxFiles) {out.truncated=true;break;}
                const auto key=LowerAscii(Utf8(it->path().filename()));
                if (!key.ends_with(".aif.png")) continue;
                const auto sig=FirstSignature(key);
                const auto pixels=Probe(it->path());
                if (sig==std::end(Catalog) || sig->name!=key || !pixels.width) {++pack.invalid;continue;}
                // Reject changed aspect ratios to protect sprite atlases.
                if (std::uint64_t(pixels.width)*sig->height!=std::uint64_t(pixels.height)*sig->width) {
                    ++pack.invalid;continue;
                }
                candidates[key].push_back({key,it->path(),pixels});
            }
            for (auto& [key,items]:candidates) {
                if (items.size()!=1) {pack.invalid+=items.size();continue;}
                selected.insert_or_assign(key,std::move(items.front()));
            }
        };
        read_layer(pack_root);
        read_layer(pack_root/"_Shared");
        if (const auto* folder=LanguageFolder(language)) read_layer(pack_root/folder);
        for (auto& [key,texture]:selected) {
            if (pack.enabled && !winners.emplace(key,out.packs.size()).second) ++pack.conflicts;
            pack.textures.push_back(std::move(texture));
        }
        out.packs.push_back(std::move(pack));
    }
    return out;
}
inline std::vector<Texture> Active(const Snapshot& snapshot) {
    std::map<std::string,Texture> chosen;
    for (const auto& pack:snapshot.packs)
        if (pack.enabled)
            for (const auto& texture:pack.textures)
                chosen.try_emplace(texture.name,texture);
    std::vector<Texture> result;
    result.reserve(chosen.size());
    for (auto& [key,texture]:chosen) result.push_back(std::move(texture));
    return result;
}
}

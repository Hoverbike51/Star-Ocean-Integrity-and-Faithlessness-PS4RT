// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Included by achievement_grade_assets.h after the common bounded HTTPS/PNG helpers.
#include <bcrypt.h>
#include <miniz.h>
#include <optional>
#include <sstream>
#include <cwchar>
#include <string_view>

namespace So5GradeAssets {
inline fs::path TrophyRoot(const fs::path& shared) {
    return shared.empty()?fs::path{}:shared/L"PS_Trophy";
}
inline fs::path ArchiveFolder(const fs::path& shared) {
    return shared.empty()?fs::path{}:TrophyRoot(shared)/L"Archives";
}
inline fs::path CacheFolder(const fs::path& shared,Style style) {
    return shared.empty()?fs::path{}:TrophyRoot(shared)/L"Cache"/(style==Style::Legacy?L"Legacy":L"Modern");
}
inline fs::path SoundPath(const fs::path& shared,Style style,bool platinum=false) {
    if(shared.empty())return {};
    return SoundFolder(shared,style)/(style==Style::Legacy?
        (platinum?L"legacy-platinum.wav":L"legacy.wav"):
        (platinum?L"modern-platinum.wav":L"modern.wav"));
}
inline constexpr unsigned NetworkPackLimit=5;
inline constexpr uint64_t CooldownSeconds=24u*60u*60u;

namespace Secure {
struct Asset {
    const wchar_t* name;
    const char* zip_name;
    size_t bytes;
    const char* sha256;
    bool png;
    size_t previous_bytes{};
    const char* previous_sha256{};
};
// Verify the published archives and keep the previous local WAV releases readable.
inline constexpr std::array<Asset,7> ModernAssets={{
    {L"platinum.png","470bd2.png",126304,"47C3128ACC0A3416467F7878EF6E1B349BCFE24E9594918FE7A1E6790289D5E2",true},
    {L"gold.png","7186c5.png",122628,"30B0B29EEBFBCCCBBC512AA69C6A80F29E4C2A94A2F9B264C1B6D8E5704E6D96",true},
    {L"silver.png","f179ed.png",125456,"491EA5B0E6D008CC4E5362D966F5CA3DECB9A9F2D3F91B7B37056C55EEF74CCF",true},
    {L"bronze.png","e61e35.png",91230,"48F317F244B9F2A72209F365A8CB9D928958780A36F169508AD045E953A48549",true},
    {L"hidden.png","b9aedd.png",211430,"1B903E25302932BBFD5B8DBF1D9676A140F3D6F2280764C11223A3426487D3B1",true},
    {L"modern.wav","modern.wav",352984,"99050832F08E91605E4E8F4E32DD2F5FA89A2DE72CEAD34A0270241D929AAE48",false,96342,"059744234354802F59285A48E9C4DA710C6BD54F826A28292C575F27C72E7B18"},
    {L"modern-platinum.wav","modern-platinum.wav",352984,"87C093276E0758A2C00538A3D6AFA8945FF5AC5FDE7AEAE4BEA032C5D128B53B",false,185662,"DEB283162DE73E91DB7E6F1CA899C4E04A2D12F07F457E03BDAF06F99166F4E4"}
}};
inline constexpr std::array<Asset,7> LegacyAssets={{
    {L"platinum.png","522ffa.png",301062,"47A205AF13E796AD97904EFAB350057FBD87681E756FE9CF7B9EB3C043BC2090",true},
    {L"gold.png","5a070c.png",192806,"5F63A92948EBDB83706ACCD800E70228F81C1E6D0FA4EDE67302163FA4EF00A0",true},
    {L"silver.png","537fb9.png",129790,"89246ADF4A7780F1860DFC01AA34E6E0F65EFAB2518BA2AFE14ED01FC81E053C",true},
    {L"bronze.png","e8f659.png",193157,"BF8D979FCCF2A2951342884EAFD6FB448AC9E1140EA73D0B1BFC0841C14FB81B",true},
    {L"hidden.png","8ebd8c.png",102323,"B9BFED2467E253F3AD43676D0CD5FD994912AD815510BD28BA469D219A90A5FD",true},
    {L"legacy.wav","legacy.wav",352984,"489AA7B345258C98CC872F37279834389D7B1E3F295F40ACC5CC34463208BF1B",false,159312,"68F55E49B7E1CF0DDEB187D4F04FB66B8A5A924CAB2C2E0C3BB4EAC94C59FD84"},
    {L"legacy-platinum.wav","legacy-platinum.wav",352984,"489AA7B345258C98CC872F37279834389D7B1E3F295F40ACC5CC34463208BF1B",false,159312,"68F55E49B7E1CF0DDEB187D4F04FB66B8A5A924CAB2C2E0C3BB4EAC94C59FD84"}
}};
inline const auto& Assets(Style style) {return style==Style::Legacy?LegacyAssets:ModernAssets;}
struct Archive {
    const wchar_t* name;
    size_t bytes;
    const char* sha256;
    unsigned first,count;
};
inline constexpr Archive ModernIconZip={L"Trophy_icons_modern.zip",668628,"F81583C3763925B9F15E1F018F79F213A4BC8037C7A1AFB56377111B9ECE4770",0,5};
inline constexpr Archive LegacyIconZip={L"Trophy_icons_Legacy.zip",911250,"5304540F15870C287082F3BCAF022D9E514CA5DCF6F944B2A794BE8AE5354607",0,5};
inline constexpr Archive ModernSoundZip={L"V5_Trophy_SFX.zip",171315,"61BE681D95A60B6433A4180A5655A60CD4C688EC1A871A9B02645FC89A753948",5,2};
inline constexpr Archive LegacySoundZip={L"V4_Trophy_SFX.zip",202488,"C47635B7364F89D3393969D9B9E69A16F8397B5087A685D8F99EE667409D5F24",5,2};
inline constexpr Archive PreviousModernSoundZip={L"PS5_Trophy_SFX.zip",161842,"C06B0C3FC5D63ED7445496607099258753900296052288746E291DAD33D4B894",5,2};
inline constexpr Archive PreviousLegacySoundZip={L"PS4_Trophy_SFX.zip",201730,"2297512254D61B93DC6346970A5036345FFAEDD836BDF2C4FF42ED40EF637B26",5,2};
inline const Archive& ArchiveSpec(Style style,bool sound) {
    return style==Style::Legacy?(sound?LegacySoundZip:LegacyIconZip):(sound?ModernSoundZip:ModernIconZip);
}
inline const Archive& PreviousSoundArchive(Style style) {
    return style==Style::Legacy?PreviousLegacySoundZip:PreviousModernSoundZip;
}
using Bytes=std::vector<unsigned char>;
using AssetSet=std::array<std::optional<Bytes>,7>;

inline std::string Sha256(const Bytes& data) {
    if(data.empty()||data.size()>64u*1024u*1024u)return {};
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    struct Close {
        BCRYPT_ALG_HANDLE& alg;BCRYPT_HASH_HANDLE& hash;
        ~Close(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
    } close{alg,hash};
    DWORD object_length=0,written=0;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0||
       BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&object_length),
                         sizeof(object_length),&written,0)<0||
       !object_length||object_length>1024*1024)return {};
    Bytes object(object_length);
    if(BCryptCreateHash(alg,&hash,object.data(),object_length,nullptr,0,0)<0||
       BCryptHashData(hash,const_cast<PUCHAR>(data.data()),ULONG(data.size()),0)<0)return {};
    std::array<unsigned char,32> digest{};
    if(BCryptFinishHash(hash,digest.data(),ULONG(digest.size()),0)<0)return {};
    constexpr char hex[]="0123456789ABCDEF";
    std::string result;result.reserve(64);
    for(auto byte:digest){result.push_back(hex[byte>>4]);result.push_back(hex[byte&15]);}
    return result;
}
inline std::optional<Bytes> ReadExact(const fs::path& path,size_t expected,size_t limit=8u*1024u*1024u) {
    if(!Detail::PlainFile(path)||!expected||expected>limit)return std::nullopt;
    std::error_code ec;
    if(fs::file_size(path,ec)!=expected||ec)return std::nullopt;
    Bytes data(expected);std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(data.data()),std::streamsize(expected))||
       in.peek()!=std::char_traits<char>::eof())return std::nullopt;
    return data;
}
inline bool Pinned(const Asset& spec,const Bytes& data) {
    const char* expected=data.size()==spec.bytes?spec.sha256:
        data.size()==spec.previous_bytes?spec.previous_sha256:nullptr;
    if(!expected||Sha256(data)!=expected)return false;
    return spec.png?Detail::PngValid(data):
        data.size()>=44 && std::memcmp(data.data(),"RIFF",4)==0 && std::memcmp(data.data()+8,"WAVE",4)==0;
}
inline std::optional<Bytes> ReadAsset(const fs::path& path,const Asset& spec) {
    auto data=ReadExact(path,spec.bytes);
    if(!data&&spec.previous_bytes)data=ReadExact(path,spec.previous_bytes);
    if(!data||!Pinned(spec,*data))return std::nullopt;
    return data;
}
inline bool PinnedFolder(const fs::path& folder,Style style,unsigned first,unsigned count) {
    if(!Detail::Dir(folder)||first+count>Assets(style).size())return false;
    for(unsigned i=first;i<first+count;++i) {
        const auto& spec=Assets(style)[i];
        if(!ReadAsset(folder/spec.name,spec))return false;
    }
    return true;
}
inline std::optional<AssetSet> ReadSet(const fs::path& folder,Style style,unsigned first,unsigned count) {
    if(!Detail::Dir(folder)||first+count>Assets(style).size())return std::nullopt;
    AssetSet set;
    for(unsigned i=first;i<first+count;++i) {
        const auto& spec=Assets(style)[i];
        set[i]=ReadAsset(folder/spec.name,spec);
        if(!set[i])return std::nullopt;
    }
    return set;
}
inline bool EnsureRoot(const fs::path& shared) {
    return !shared.empty()&&Detail::CreateDirectorySafe(shared)&&Detail::CreateDirectorySafe(TrophyRoot(shared));
}
inline fs::path UniqueSibling(const fs::path& parent,const wchar_t* prefix) {
    static std::atomic_uint serial{0};
    for(unsigned attempt=0;attempt<32;++attempt) {
        auto path=parent/(std::wstring(prefix)+L"-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial));
        if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND)return path;
    }
    return {};
}
inline bool WriteNew(const fs::path& file,const Bytes& bytes) {
    if(file.empty()||bytes.empty()||bytes.size()>8u*1024u*1024u)return false;
    HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool ok=WriteFile(h,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&
        written==bytes.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok)DeleteFileW(file.c_str()); // only a file CREATED by this call
    return ok;
}
// Inspect only known regular filenames. Unknown files/reparse points are preserved
// in place (fail closed). Copy only valid assets into the staged replacement.
struct ExistingSnapshot {
    AssetSet valid;
    std::array<bool,7> present{};
    std::array<uint64_t,7> lengths{};
    std::array<fs::file_time_type,7> stamps{};
    bool operator==(const ExistingSnapshot&)const=default;
};
inline std::optional<ExistingSnapshot> Existing(const fs::path& folder,Style style) {
    if(!Detail::Dir(folder))return std::nullopt;
    ExistingSnapshot result;
    std::error_code ec;
    for(const auto& item:fs::directory_iterator(folder,ec)) {
        const auto filename=item.path().filename().wstring();
        unsigned id=0;
        while(id<Assets(style).size()&&_wcsicmp(filename.c_str(),Assets(style)[id].name)!=0)++id;
        if(id>=Assets(style).size()||result.present[id]||!Detail::PlainFile(item.path()))return std::nullopt;
        result.present[id]=true;
        result.lengths[id]=fs::file_size(item.path(),ec);
        if(ec)return std::nullopt;
        result.stamps[id]=fs::last_write_time(item.path(),ec);
        if(ec)return std::nullopt;
        result.valid[id]=ReadAsset(item.path(),Assets(style)[id]);
    }
    if(ec)return std::nullopt;
    return result;
}
struct StagedFolder {
    fs::path folder;
    Style style=Style::Modern;
    ~StagedFolder(){
        if(folder.empty()||!Detail::Dir(folder))return;
        for(const auto& spec:Assets(style))DeleteFileW((folder/spec.name).c_str());
        RemoveDirectoryW(folder.c_str()); // never recursive
    }
};
inline Result Publish(const fs::path& destination,Style style,const AssetSet& incoming) {
    if(destination.empty()||!Detail::CreateDirectorySafe(destination.parent_path()))return {false,false,L"Cannot create asset directory."};
    bool any=false,complete=true;
    for(unsigned i=0;i<incoming.size();++i)if(incoming[i]){
        any=true;
        const auto& spec=Assets(style)[i];
        if(!Pinned(spec,*incoming[i]))return {false,false,L"Asset SHA-256 mismatch."};
        complete &= bool(ReadAsset(destination/spec.name,spec));
    }
    if(!any)return {false,false,L"Empty asset set."};
    const auto flags=GetFileAttributesW(destination.c_str());
    const bool existed=flags!=INVALID_FILE_ATTRIBUTES;
    if(existed&&!Detail::Dir(destination))return {false,false,L"Destination is not a plain directory."};
    if(existed && complete)return {true,false,L"Exact assets already installed."};
    ExistingSnapshot old;
    AssetSet merged;
    if(existed) {
        auto existing=Existing(destination,style);
        if(!existing)return {false,false,L"Existing unrelated or linked files preserved; move them manually before repair."};
        old=std::move(*existing);merged=old.valid;
    }
    for(unsigned i=0;i<incoming.size();++i)if(incoming[i])merged[i]=incoming[i];
    StagedFolder stage{UniqueSibling(destination.parent_path(),L".so5-verified-stage"),style};
    if(stage.folder.empty()||!CreateDirectoryW(stage.folder.c_str(),nullptr)){
        stage.folder.clear();return {false,false,L"Cannot create staging directory."};
    }
    for(unsigned i=0;i<merged.size();++i)if(merged[i]){
        const auto& spec=Assets(style)[i];
        if(!WriteNew(stage.folder/spec.name,*merged[i])||!ReadAsset(stage.folder/spec.name,spec))
            return {false,false,L"Staged asset failed verification."};
    }
    fs::path backup;
    if(existed) {
        backup=UniqueSibling(destination.parent_path(),L".so5-asset-rollback");
        if(backup.empty()||!MoveFileW(destination.c_str(),backup.c_str()))
            return {false,false,L"Existing asset directory could not be preserved."};
        // Check for a concurrent writer before replacing the verified folder.
        const auto snapshot=Existing(backup,style);
        if(!snapshot||*snapshot!=old){
            MoveFileW(backup.c_str(),destination.c_str());
            return {false,false,L"Asset directory changed during transaction; original preserved."};
        }
    }
    if(!MoveFileW(stage.folder.c_str(),destination.c_str())){
        if(existed)MoveFileW(backup.c_str(),destination.c_str());
        return {false,false,L"Cannot publish verified pack; original preserved."};
    }
    stage.folder.clear();
    // On success remove only the known files captured in the rollback snapshot.
    if(existed && Existing(backup,style)==old) {
        for(unsigned i=0;i<old.present.size();++i)
            if(old.present[i])DeleteFileW((backup/Assets(style)[i].name).c_str());
        RemoveDirectoryW(backup.c_str());
    }
    return {true,false,L"Exact assets installed."};
}
inline std::optional<Bytes> ReadArchive(const fs::path& path,const Archive& spec) {
    auto data=ReadExact(path,spec.bytes,2u*1024u*1024u);
    if(!data||Sha256(*data)!=spec.sha256)return std::nullopt;
    return data;
}
inline std::optional<AssetSet> Extract(const Bytes& archive,Style style,const Archive& spec) {
    // The full archive must be exact BEFORE miniz sees it.
    if(archive.size()!=spec.bytes||Sha256(archive)!=spec.sha256||spec.bytes>2u*1024u*1024u||
       spec.first+spec.count>Assets(style).size())return std::nullopt;
    mz_zip_archive zip{};
    if(!mz_zip_reader_init_mem(&zip,archive.data(),archive.size(),0))return std::nullopt;
    struct End {mz_zip_archive& zip;~End(){mz_zip_reader_end(&zip);}} end{zip};
    if(mz_zip_reader_get_num_files(&zip)!=spec.count)return std::nullopt;
    AssetSet result;
    for(mz_uint n=0;n<spec.count;++n){
        mz_zip_archive_file_stat stat{};
        const auto name_length=mz_zip_reader_get_filename(&zip,n,nullptr,0);
        if(name_length<2||name_length>96||!mz_zip_reader_file_stat(&zip,n,&stat)||
           stat.m_is_directory||stat.m_is_encrypted||!stat.m_is_supported||
           (stat.m_external_attr&FILE_ATTRIBUTE_REPARSE_POINT))return std::nullopt;
        const unsigned kind=(stat.m_external_attr>>16)&0170000;
        if(kind&&kind!=0100000)return std::nullopt;
        char name[96]{};
        if(mz_zip_reader_get_filename(&zip,n,name,sizeof(name))!=name_length)return std::nullopt;
        // Exact flat entry names only; never construct a path from an archive entry.
        unsigned id=spec.first;
        while(id<spec.first+spec.count&&std::string_view(name)!=Assets(style)[id].zip_name)++id;
        if(id>=spec.first+spec.count||result[id])return std::nullopt;
        const auto& asset=Assets(style)[id];
        if((stat.m_uncomp_size!=asset.bytes&&stat.m_uncomp_size!=asset.previous_bytes)||stat.m_uncomp_size>8u*1024u*1024u||
           stat.m_comp_size>archive.size())return std::nullopt;
        Bytes data(size_t(stat.m_uncomp_size));
        if(!mz_zip_reader_extract_to_mem(&zip,n,data.data(),data.size(),0)||!Pinned(asset,data))return std::nullopt;
        result[id]=std::move(data);
    }
    for(unsigned i=spec.first;i<spec.first+spec.count;++i)if(!result[i])return std::nullopt;
    return result;
}
inline bool CacheArchive(const fs::path& shared,const Archive& spec,const Bytes& bytes) {
    if(!EnsureRoot(shared)||!Detail::CreateDirectorySafe(ArchiveFolder(shared))||
       bytes.size()!=spec.bytes||Sha256(bytes)!=spec.sha256)return false;
    const auto path=ArchiveFolder(shared)/spec.name;
    const bool present=GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;
    if(present&&ReadArchive(path,spec))return true;
    if(present&&!Detail::PlainFile(path))return false;
    const auto temp=UniqueSibling(ArchiveFolder(shared),L".so5-archive-stage");
    if(temp.empty()||!WriteNew(temp,bytes))return false;
    if(!ReadArchive(temp,spec)){DeleteFileW(temp.c_str());return false;}
    fs::path backup;
    if(present){
        backup=UniqueSibling(ArchiveFolder(shared),L".so5-preserved-archive");
        if(backup.empty()||!Detail::PlainFile(path)||!MoveFileW(path.c_str(),backup.c_str())){
            DeleteFileW(temp.c_str());return false;
        }
    }
    if(MoveFileW(temp.c_str(),path.c_str()))return true;
    if(present)MoveFileW(backup.c_str(),path.c_str());
    DeleteFileW(temp.c_str());
    return bool(ReadArchive(path,spec)); // another exact import is harmless
}
inline fs::path OldFolder(const fs::path& shared,Style style) {
    return shared/L"grades"/(style==Style::Legacy?L"legacy":L"2023");
}
inline std::optional<fs::path> FindArchive(const fs::path& shared,Style style,bool sound) {
    const auto& spec=ArchiveSpec(style,sound);
    const std::array<fs::path,5> directories={
        ArchiveFolder(shared),shared/L"grades",OldFolder(shared,style),
        shared/L"sounds",shared/L"Archives"
    };
    for(const auto& directory:directories) {
        if(!Detail::Dir(directory))continue;
        if(ReadArchive(directory/spec.name,spec))return directory/spec.name;
        if(sound) {
            const auto& previous=PreviousSoundArchive(style);
            if(ReadArchive(directory/previous.name,previous))return directory/previous.name;
        }
        if(!sound&&style==Style::Modern&&ReadArchive(directory/L"Trophy_icons_2023.zip",spec))
            return directory/L"Trophy_icons_2023.zip";
    }
    return std::nullopt;
}
// Remove only exact redundant PNGs under an exclusive handle, preserving unknown,
// altered, linked and busy assets. The verified ZIP remains the recovery source.
inline void RemoveRedundantCache(const fs::path& shared,Style style) {
    const auto& spec=ArchiveSpec(style,false);
    if(!Detail::Dir(ArchiveFolder(shared))||!ReadArchive(ArchiveFolder(shared)/spec.name,spec))return;
    if(!Detail::Dir(TrophyRoot(shared)/L"Cache"))return;
    const auto folder=CacheFolder(shared,style);
    if(!Detail::Dir(folder))return;
    for(unsigned i=0;i<5;++i){
        const auto& asset=Assets(style)[i];
        const auto path=folder/asset.name;
        HANDLE h=CreateFileW(path.c_str(),GENERIC_READ|DELETE,0,nullptr,OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)continue;
        BY_HANDLE_FILE_INFORMATION info{};
        if(GetFileInformationByHandle(h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
            info.nNumberOfLinks==1&&info.nFileSizeHigh==0&&info.nFileSizeLow==asset.bytes){
            Bytes bytes(asset.bytes);DWORD read=0;
            if(ReadFile(h,bytes.data(),DWORD(bytes.size()),&read,nullptr)&&read==bytes.size()&&Pinned(asset,bytes)){
                FILE_DISPOSITION_INFO disposition{TRUE};
                SetFileInformationByHandle(h,FileDispositionInfo,&disposition,sizeof(disposition));
            }
        }
        CloseHandle(h);
    }
    RemoveDirectoryW(folder.c_str()); // only when empty
}
inline Result Import(const fs::path& shared,Style style,const fs::path& source,bool sound,const Progress& progress={}) {
    if(!EnsureRoot(shared))return {false,false,L"Invalid shared trophy directory."};
    if(progress&&!progress(0,sound?2:5))return {false,true,L"Cancelled."};
    const auto* spec=&ArchiveSpec(style,sound);
    auto raw=ReadArchive(source,*spec);
    if(!raw&&sound) {
        spec=&PreviousSoundArchive(style);
        raw=ReadArchive(source,*spec);
    }
    if(!raw)return {false,false,L"Archive SHA-256 mismatch; source preserved."};
    const auto assets=Extract(*raw,style,*spec);
    if(!assets)return {false,false,L"Archive entries do not match approved assets."};
    if(progress&&!progress(spec->count,spec->count))return {false,true,L"Cancelled."};
    if(!CacheArchive(shared,*spec,*raw))return {false,false,L"Cannot cache archive; existing archive preserved."};
    auto result=Publish(sound?SoundFolder(shared,style):Folder(shared,style),style,*assets);
    if(result.ok&&!sound)RemoveRedundantCache(shared,style);
    return result;
}

// Separate from PS_Trophy (including its caches), so reinstallation/migration of
// verified local assets never resets or consumes the persisted network quota.
struct Quota {
    unsigned successes=0;
    uint64_t blocked_until=0;
    uint64_t last_success=0;
};
inline fs::path QuotaPath(const fs::path& shared){return shared/L"trophy-download-limiter.dat";}
inline uint64_t UtcSeconds() {
    FILETIME time{};GetSystemTimeAsFileTime(&time);
    ULARGE_INTEGER value{};value.LowPart=time.dwLowDateTime;value.HighPart=time.dwHighDateTime;
    constexpr uint64_t epoch=116444736000000000ull;
    return value.QuadPart>=epoch?(value.QuadPart-epoch)/10000000ull:0;
}
inline bool ValidQuota(const Quota& q) {
    if(q.successes>NetworkPackLimit||q.last_success>UINT64_MAX-CooldownSeconds)return false;
    if(q.successes==0)return q.blocked_until==0&&q.last_success==0;
    if(!q.last_success)return false;
    return q.successes==NetworkPackLimit?q.blocked_until==q.last_success+CooldownSeconds:q.blocked_until==0;
}
inline std::optional<Quota> ReadQuota(const fs::path& shared) {
    const auto path=QuotaPath(shared);
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES){
        const auto error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND?
            std::optional<Quota>(Quota{}):std::nullopt;
    }
    if(!Detail::PlainFile(path))return std::nullopt;
    std::error_code ec;
    const auto size=fs::file_size(path,ec);
    if(ec||!size||size>160)return std::nullopt;
    std::ifstream in(path,std::ios::binary);
    std::string magic;unsigned version=0;Quota q;
    if(!(in>>magic>>version>>q.successes>>q.blocked_until>>q.last_success)||
       magic!="SO5-TROPHY-DOWNLOADS"||version!=1||!ValidQuota(q))return std::nullopt;
    in>>std::ws;
    if(in.peek()!=std::char_traits<char>::eof())return std::nullopt;
    return q;
}
inline uint64_t Remaining(const Quota& q,uint64_t now) {
    if(!ValidQuota(q)||!now||now<q.last_success)return CooldownSeconds; // clock rollback fails closed
    return q.blocked_until>now?q.blocked_until-now:0;
}
inline bool RecordSuccess(Quota& q,uint64_t now) {
    if(Remaining(q,now)||now>UINT64_MAX-CooldownSeconds)return false;
    if(q.blocked_until && now>=q.blocked_until)q={};
    ++q.successes;q.last_success=now;
    if(q.successes==NetworkPackLimit)q.blocked_until=now+CooldownSeconds;
    return ValidQuota(q);
}
struct QuotaLock {
    HANDLE value=INVALID_HANDLE_VALUE;
    explicit QuotaLock(const fs::path& shared) {
        const auto path=shared/L"trophy-download-limiter.lock";
        const auto flags=GetFileAttributesW(path.c_str());
        if(flags!=INVALID_FILE_ATTRIBUTES&&(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return;
        value=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(value!=INVALID_HANDLE_VALUE){
            BY_HANDLE_FILE_INFORMATION info{};
            if(!GetFileInformationByHandle(value,&info)||
               (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){
                CloseHandle(value);value=INVALID_HANDLE_VALUE;
            }
        }
    }
    ~QuotaLock(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    explicit operator bool()const{return value!=INVALID_HANDLE_VALUE;}
    QuotaLock(const QuotaLock&)=delete;QuotaLock& operator=(const QuotaLock&)=delete;
};
inline bool WriteQuota(const fs::path& shared,const Quota& q) {
    if(!Detail::Dir(shared)||!ValidQuota(q))return false;
    const auto path=QuotaPath(shared);
    const auto flags=GetFileAttributesW(path.c_str());
    if(flags!=INVALID_FILE_ATTRIBUTES&&!Detail::PlainFile(path))return false;
    const std::string text="SO5-TROPHY-DOWNLOADS 1\n"+std::to_string(q.successes)+" "+
        std::to_string(q.blocked_until)+" "+std::to_string(q.last_success)+"\n";
    const auto temp=UniqueSibling(shared,L".so5-quota-stage");
    if(temp.empty()||!WriteNew(temp,Bytes(text.begin(),text.end())))return false;
    if(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(temp.c_str());return false;
}
inline bool CanPublish(const fs::path& folder,Style style) {
    const auto flags=GetFileAttributesW(folder.c_str());
    if(flags==INVALID_FILE_ATTRIBUTES) {
        const auto error=GetLastError();
        return error==ERROR_PATH_NOT_FOUND||error==ERROR_FILE_NOT_FOUND;
    }
    return bool(Existing(folder,style));
}
} // namespace Secure

inline bool PackReady(const fs::path& shared,Style style) {
    try{return !shared.empty()&&Detail::Dir(shared)&&Detail::Dir(TrophyRoot(shared))&&
        Detail::Dir(ThemeFolder(shared,style))&&
        Secure::PinnedFolder(Folder(shared,style),style,0,5);}catch(...){return false;}
}
inline bool SoundReady(const fs::path& shared,Style style) {
    try{return !shared.empty()&&Detail::Dir(shared)&&Detail::Dir(TrophyRoot(shared))&&
        Detail::Dir(ThemeFolder(shared,style))&&
        Secure::PinnedFolder(SoundFolder(shared,style),style,5,2);}catch(...){return false;}
}
inline fs::path InstalledFolder(const fs::path& shared,Style style,bool sound) {
    if(sound?SoundReady(shared,style):PackReady(shared,style))
        return sound?SoundFolder(shared,style):Folder(shared,style);
    const auto flat=ThemeFolder(shared,style);
    if(Detail::Dir(shared)&&Detail::Dir(TrophyRoot(shared))&&
       Secure::PinnedFolder(flat,style,sound?5:0,sound?2:5))return flat;
    return {};
}
inline fs::path IconArchivePath(const fs::path& shared,Style style) {
    return shared.empty()?fs::path{}:ArchiveFolder(shared)/Secure::ArchiveSpec(style,false).name;
}
inline fs::path SoundArchivePath(const fs::path& shared,Style style) {
    return shared.empty()?fs::path{}:ArchiveFolder(shared)/Secure::ArchiveSpec(style,true).name;
}
inline Result ImportIconArchive(const fs::path& shared,Style style,const fs::path& source,const Progress& progress={}) {
    try{return Secure::Import(shared,style,source,false,progress);}
    catch(...){return {false,false,L"Unexpected error while importing icon archive."};}
}
inline Result ImportSoundArchive(const fs::path& shared,Style style,const fs::path& source,const Progress& progress={}) {
    try{return Secure::Import(shared,style,source,true,progress);}
    catch(...){return {false,false,L"Unexpected error while importing local sound archive."};}
}
inline Result EnsureLocalSounds(const fs::path& shared,Style style,const Progress& progress={}) {
    try {
        if(!Secure::EnsureRoot(shared))return {false,false,L"Invalid shared trophy directory."};
        if(SoundReady(shared,style))return {true,false,L"Local sound assets already installed."};
        if(const auto archive=Secure::FindArchive(shared,style,true))
            return ImportSoundArchive(shared,style,*archive,progress);
        if(const auto flat=Secure::ReadSet(ThemeFolder(shared,style),style,5,2))
            return Secure::Publish(SoundFolder(shared,style),style,*flat);
        // Owner-supplied WAVs from previous launcher builds. Read-only source.
        if(const auto old=Secure::ReadSet(shared/L"sounds",style,5,2))
            return Secure::Publish(SoundFolder(shared,style),style,*old);
        return {false,false,L"Local authorized sound archive or exact WAV pair required."};
    } catch(...){return {false,false,L"Unexpected error while restoring local sounds."};}
}
inline Result MigrateLegacyPack(const fs::path& shared,Style style) {
    try {
        if(!Secure::EnsureRoot(shared))return {false,false,L"Invalid shared trophy directory."};
        if(const auto archive=Secure::FindArchive(shared,style,false))
            return ImportIconArchive(shared,style,*archive);
        if(PackReady(shared,style))return {true,false,L"Exact icon pack already installed."};
        if(const auto flat=Secure::ReadSet(ThemeFolder(shared,style),style,0,5))
            return Secure::Publish(Folder(shared,style),style,*flat);
        if(const auto old=Secure::ReadSet(Secure::OldFolder(shared,style),style,0,5)) {
            const auto cached=Secure::Publish(CacheFolder(shared,style),style,*old);
            const auto result=Secure::Publish(Folder(shared,style),style,*old);
            if(result.ok) {
                (void)cached; // old folder remains a valid offline recovery source even if the cache cannot be created
                return {true,false,L"Verified old icons copied; old assets preserved."};
            }
            return result;
        }
        return {false,false,L"No matching legacy icon assets."};
    }catch(...){return {false,false,L"Unexpected error while migrating local pack."};}
}
inline uint64_t CooldownRemainingSeconds(const fs::path& shared,bool developer_exempt=false) {
    if(developer_exempt)return 0;
    try{
        if(shared.empty())return CooldownSeconds;
        const auto quota=Secure::ReadQuota(shared);
        return quota?Secure::Remaining(*quota,Secure::UtcSeconds()):CooldownSeconds;
    }catch(...){return CooldownSeconds;}
}
namespace Secure {
// The two fetchers are separate and only injected by isolated QA tests.
template<class ArchiveFetcher,class PngFetcher>
inline Result AcquirePack(const fs::path& shared,Style style,const Progress& progress,bool developer_exempt,
    bool sound,bool png_mirror,ArchiveFetcher&& fetch_zip,PngFetcher&& fetch_png) {
    try {
        const auto& spec=ArchiveSpec(style,sound);
        const Progress report=[&](unsigned done,unsigned){return !progress||progress(done,spec.count);};
        if(!EnsureRoot(shared))return {false,false,L"Invalid shared trophy directory."};
        if(!report(0,spec.count))return {false,true,L"Cancelled."};
        const bool ready=sound?SoundReady(shared,style):PackReady(shared,style);
        const auto destination=sound?SoundFolder(shared,style):Folder(shared,style);
        const auto theme=ThemeFolder(shared,style);
        const DWORD theme_attributes=GetFileAttributesW(theme.c_str());
        if(theme_attributes!=INVALID_FILE_ATTRIBUTES&&!Detail::Dir(theme))
            return {false,false,L"Theme directory is not a plain directory."};
        if(!CanPublish(destination,style)&&!ready)
            return {false,false,L"Existing non-matching/manual assets preserved; use exact approved files."};
        // Check the verified archive before loose images, even if the active pack is already complete.
        const auto local=[&]()->std::optional<Result>{
            if(sound) {
                auto result=EnsureLocalSounds(shared,style,report);
                if(result.ok||result.cancelled)return result;
                return std::nullopt;
            }
            if(const auto archive=FindArchive(shared,style,false))
                return ImportIconArchive(shared,style,*archive,progress);
            if(PackReady(shared,style)){
                if(!Detail::Continue(progress,5))return Result{false,true,L"Cancelled."};
                // Older direct PNG installs remain recoverable when no verified ZIP exists.
                if(const auto icons=ReadSet(Folder(shared,style),style,0,5))
                    (void)Publish(CacheFolder(shared,style),style,*icons);
                return Result{true,false,L"Exact grade pack already complete."};
            }
            if(const auto flat=ReadSet(theme,style,0,5)){
                if(!Detail::Continue(progress,5))return Result{false,true,L"Cancelled."};
                return Publish(destination,style,*flat);
            }
            if(const auto cached=ReadSet(CacheFolder(shared,style),style,0,5)){
                if(!Detail::Continue(progress,5))return Result{false,true,L"Cancelled."};
                return Publish(Folder(shared,style),style,*cached);
            }
            if(const auto old=ReadSet(OldFolder(shared,style),style,0,5)){
                if(!Detail::Continue(progress,5))return Result{false,true,L"Cancelled."};
                (void)Publish(CacheFolder(shared,style),style,*old);
                return Publish(Folder(shared,style),style,*old);
            }
            return std::nullopt;
        };
        if(const auto found=local())return *found;
        // The lock spans acquisition, publication and quota commit. Recheck verified
        // local assets before checking quota, so a concurrent restoration is free.
        QuotaLock lock(shared);
        if(!lock)return {false,false,L"Another acquisition is active or quota storage is unavailable."};
        if(const auto found=local())return *found;
        auto quota=developer_exempt?std::optional<Quota>(Quota{}):ReadQuota(shared);
        if(!quota)return {false,false,L"Download quota state invalid; online acquisition disabled.",CooldownSeconds};
        const auto remaining=developer_exempt?0:Remaining(*quota,UtcSeconds());
        if(remaining)return {false,false,L"Network acquisition cooldown active.",remaining};
        AssetSet icons;
        fs::path recovery_path;
        if(!png_mirror){
            Bytes archive;
            auto got=fetch_zip(style,spec.bytes,archive,report);
            if(!got.ok){got.source_unavailable=!got.cancelled;return got;}
            auto verified=Extract(archive,style,spec);
            if(!verified)return {false,false,L"ZIP SHA-256 or entries mismatch; nothing installed.",0,false,true};
            if(!report(spec.count,spec.count))return {false,true,L"Cancelled."};
            if(!CacheArchive(shared,spec,archive))return {false,false,L"Cannot cache archive; existing archive preserved."};
            recovery_path=ArchiveFolder(shared)/spec.name;
            icons=std::move(*verified);
        } else {
            if(!CanPublish(CacheFolder(shared,style),style))
                return {false,false,L"Existing non-matching cache preserved; use an exact local archive."};
            for(unsigned i=0;i<5;++i){
                if(!Detail::Continue(progress,i))return {false,true,L"Cancelled."};
                Bytes bytes;
                auto got=fetch_png(style,i,bytes,progress);
                if(!got.ok)return got;
                if(!Pinned(Assets(style)[i],bytes))
                    return {false,false,std::wstring(Names[i])+L": downloaded SHA-256 mismatch; nothing installed."};
                icons[i]=std::move(bytes);
                if(!Detail::Continue(progress,i+1))return {false,true,L"Cancelled."};
            }
            const auto cached=Publish(CacheFolder(shared,style),style,icons);
            if(!cached.ok)return cached;
            recovery_path=CacheFolder(shared,style);
        }
        // Only a completely verified network acquisition consumes a slot.
        if(!developer_exempt&&(!RecordSuccess(*quota,UtcSeconds())||!WriteQuota(shared,*quota))){
            const auto quarantine=UniqueSibling(recovery_path.parent_path(),L".so5-uncommitted-cache");
            if(!quarantine.empty())MoveFileW(recovery_path.c_str(),quarantine.c_str());
            return {false,false,L"Quota commit failed; network pack not activated.",CooldownSeconds};
        }
        auto result=Publish(destination,style,icons);
        if(result.ok&&!sound&&!png_mirror)RemoveRedundantCache(shared,style);
        result.network_acquired=true;
        if(!developer_exempt)result.retry_after_seconds=Remaining(*quota,UtcSeconds());
        if(result.ok)result.detail=png_mirror?L"Five exact icons acquired from the secondary mirror.":L"Exact ZIP acquired, retained and extracted.";
        return result;
    } catch(...){return {false,false,L"Unexpected error while preparing the trophy pack."};}
}
template<class ArchiveFetcher,class PngFetcher>
inline Result AcquireIcons(const fs::path& shared,Style style,const Progress& progress,bool developer_exempt,
    bool png_mirror,ArchiveFetcher&& fetch_zip,PngFetcher&& fetch_png) {
    return AcquirePack(shared,style,progress,developer_exempt,false,png_mirror,fetch_zip,fetch_png);
}
} // namespace Secure
inline Result DownloadPack(const fs::path& shared,Style style,const Progress& progress={},bool developer_exempt=false) {
    return Secure::AcquireIcons(shared,style,progress,developer_exempt,false,Detail::FetchIconArchive,Detail::Fetch);
}
inline Result DownloadPngMirrorPack(const fs::path& shared,Style style,const Progress& progress={},bool developer_exempt=false) {
    return Secure::AcquireIcons(shared,style,progress,developer_exempt,true,Detail::FetchIconArchive,Detail::Fetch);
}
inline Result DownloadSoundPack(const fs::path& shared,Style style,const Progress& progress={},bool developer_exempt=false) {
    const auto fetch=[](Style selected,size_t size,Secure::Bytes& bytes,const Progress& update) {
        return Detail::FetchMediaFireArchive(selected,true,size,bytes,update);
    };
    return Secure::AcquirePack(shared,style,progress,developer_exempt,true,false,fetch,Detail::Fetch);
}
} // namespace So5GradeAssets

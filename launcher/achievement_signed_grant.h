// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace So5TrophyGrant {
using Bytes = std::vector<unsigned char>;
inline constexpr std::string_view Magic = "SO5DAT01";
inline constexpr size_t PublicKeySize = sizeof(BCRYPT_ECCKEY_BLOB)+64;
inline constexpr size_t PrivateKeySize = sizeof(BCRYPT_ECCKEY_BLOB)+96;
inline constexpr size_t SignatureSize = 64;
inline constexpr size_t HeaderSize = 8+32+9+1;
inline constexpr size_t MaxFileSize = HeaderSize+40+SignatureSize;
using PublicKey = std::array<unsigned char,PublicKeySize>;
using PrivateKey = std::array<unsigned char,PrivateKeySize>;
struct Algorithm {
    BCRYPT_ALG_HANDLE handle{};
    explicit Algorithm(LPCWSTR name) {
        if(BCryptOpenAlgorithmProvider(&handle,name,nullptr,0)<0)handle=nullptr;
    }
    ~Algorithm(){if(handle)BCryptCloseAlgorithmProvider(handle,0);}
    Algorithm(const Algorithm&)=delete;
    Algorithm& operator=(const Algorithm&)=delete;
};
struct Key {
    BCRYPT_KEY_HANDLE handle{};
    ~Key(){if(handle)BCryptDestroyKey(handle);}
    Key()=default;
    Key(const Key&)=delete;
    Key& operator=(const Key&)=delete;
};
inline bool InstallationValid(std::string_view token) {
    if(token.size()!=32)return false;
    bool letter=false,digit=false;
    for(char c:token) {
        if(c>='A'&&c<='Z')letter=true;
        else if(c>='0'&&c<='9')digit=true;
        else return false;
    }
    return letter&&digit;
}
inline bool GameValid(std::string_view game) {
    return game=="CUSA03219" || game=="CUSA03246" ||
        game=="CUSA01722" || game=="CUSA03567";
}
inline bool KeyFormat(std::span<const unsigned char> key,bool privateKey) {
    if(key.size()!=(privateKey?PrivateKeySize:PublicKeySize))return false;
    BCRYPT_ECCKEY_BLOB header{};
    std::memcpy(&header,key.data(),sizeof(header));
    return header.cbKey==32 &&
        header.dwMagic==(privateKey?BCRYPT_ECDSA_PRIVATE_P256_MAGIC:BCRYPT_ECDSA_PUBLIC_P256_MAGIC);
}
inline std::optional<Bytes> ReadBounded(const std::filesystem::path& path,size_t limit) {
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return std::nullopt;
    LARGE_INTEGER size{};
    BY_HANDLE_FILE_INFORMATION info{};
    bool good=GetFileType(h)==FILE_TYPE_DISK && GetFileInformationByHandle(h,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        GetFileSizeEx(h,&size) && size.QuadPart>0 &&
        static_cast<unsigned long long>(size.QuadPart)<=limit;
    Bytes bytes(good?static_cast<size_t>(size.QuadPart):0);
    DWORD actual{};
    if(good)good=ReadFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&actual,nullptr)&&actual==bytes.size();
    CloseHandle(h);
    if(!good)return std::nullopt;
    return bytes;
}
inline bool WriteNew(const std::filesystem::path& path,std::span<const unsigned char> bytes) {
    if(bytes.empty()||bytes.size()>65536)return false;
    HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD done{};
    bool ok=WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&done,nullptr)&&
        done==bytes.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok)DeleteFileW(path.c_str()); // only a file created by this invocation
    return ok;
}
inline bool Hash(std::span<const unsigned char> body,std::array<unsigned char,32>& out) {
    if(body.empty()||body.size()>MaxFileSize)return false;
    Algorithm alg(BCRYPT_SHA256_ALGORITHM);
    if(!alg.handle)return false;
    DWORD length{},n{};
    if(BCryptGetProperty(alg.handle,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&length),
         sizeof(length),&n,0)<0 || !length || length>65536)return false;
    Bytes object(length);
    BCRYPT_HASH_HANDLE hash{};
    if(BCryptCreateHash(alg.handle,&hash,object.data(),length,nullptr,0,0)<0)return false;
    bool good=BCryptHashData(hash,const_cast<PUCHAR>(body.data()),static_cast<ULONG>(body.size()),0)>=0 &&
        BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)>=0;
    BCryptDestroyHash(hash);
    return good;
}
inline bool Import(Algorithm& alg,Key& key,std::span<const unsigned char> bytes,bool privateKey) {
    return alg.handle && KeyFormat(bytes,privateKey) &&
        BCryptImportKeyPair(alg.handle,nullptr,privateKey?BCRYPT_ECCPRIVATE_BLOB:BCRYPT_ECCPUBLIC_BLOB,
            &key.handle,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)>=0;
}
inline std::optional<Bytes> Payload(std::string_view token,std::string_view game,std::span<const int> ids) {
    if(!InstallationValid(token)||!GameValid(game)||ids.empty()||ids.size()>40)return std::nullopt;
    std::vector<int> sorted(ids.begin(),ids.end());
    std::sort(sorted.begin(),sorted.end());
    if(sorted.front()<1||sorted.back()>40||
       std::adjacent_find(sorted.begin(),sorted.end())!=sorted.end())return std::nullopt;
    Bytes out(Magic.begin(),Magic.end());
    out.insert(out.end(),token.begin(),token.end());
    out.insert(out.end(),game.begin(),game.end());
    out.push_back(static_cast<unsigned char>(sorted.size()));
    for(int id:sorted)out.push_back(static_cast<unsigned char>(id));
    return out;
}
inline std::optional<Bytes> Sign(std::string_view token,std::string_view game,std::span<const int> ids,
                                 std::span<const unsigned char> privateKey) {
    auto body=Payload(token,game,ids);
    if(!body)return std::nullopt;
    std::array<unsigned char,32> digest{};
    if(!Hash(*body,digest))return std::nullopt;
    Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    Key key;
    if(!Import(alg,key,privateKey,true))return std::nullopt;
    std::array<unsigned char,SignatureSize> sig{};
    ULONG n{};
    if(BCryptSignHash(key.handle,nullptr,digest.data(),static_cast<ULONG>(digest.size()),sig.data(),
        static_cast<ULONG>(sig.size()),&n,0)<0||n!=sig.size())return std::nullopt;
    body->insert(body->end(),sig.begin(),sig.end());
    return body;
}
inline std::optional<std::vector<int>> Verify(std::span<const unsigned char> bytes,
    std::span<const unsigned char> publicKey,std::string_view token,std::string_view game) {
    if(!InstallationValid(token)||!GameValid(game)||
       bytes.size()<HeaderSize+1+SignatureSize||bytes.size()>MaxFileSize ||
       std::memcmp(bytes.data(),Magic.data(),Magic.size()) ||
       std::memcmp(bytes.data()+8,token.data(),32) ||
       std::memcmp(bytes.data()+40,game.data(),9))return std::nullopt;
    const auto count=bytes[49];
    if(!count||count>40||bytes.size()!=HeaderSize+count+SignatureSize)return std::nullopt;
    std::vector<int> ids;
    for(size_t i=0;i<count;++i) {
        const int id=bytes[HeaderSize+i];
        if(id<1||id>40||(!ids.empty()&&id<=ids.back()))return std::nullopt;
        ids.push_back(id);
    }
    const auto body=bytes.first(HeaderSize+count);
    std::array<unsigned char,32> digest{};
    Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    Key key;
    if(!Import(alg,key,publicKey,false)||!Hash(body,digest) ||
       BCryptVerifySignature(key.handle,nullptr,digest.data(),static_cast<ULONG>(digest.size()),
        const_cast<PUCHAR>(bytes.data()+body.size()),SignatureSize,0)<0)return std::nullopt;
    return ids;
}
// DPAPI proof binds a public token to the Windows account/machine; copying the
// unencrypted catalogue and data file alone cannot authorize an import elsewhere.
inline bool CheckBinding(const std::filesystem::path& path,std::string_view identity) {
    auto protectedBytes=ReadBounded(path,8192);if(!protectedBytes)return false;
    DATA_BLOB input{static_cast<DWORD>(protectedBytes->size()),protectedBytes->data()},output{};
    if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
    bool matches=output.cbData==identity.size() && std::memcmp(output.pbData,identity.data(),identity.size())==0;
    SecureZeroMemory(output.pbData,output.cbData);LocalFree(output.pbData);return matches;
}
inline bool StoreBinding(const std::filesystem::path& path,std::string_view identity) {
    if(identity.empty() || identity.size()>512)return false;
    DATA_BLOB input{static_cast<DWORD>(identity.size()),reinterpret_cast<BYTE*>(const_cast<char*>(identity.data()))},output{};
    if(!CryptProtectData(&input,L"SO5 local catalogue identity",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
    static volatile LONG sequence{};
    const auto temporary=std::filesystem::path(path.wstring()+L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(InterlockedIncrement(&sequence)));
    bool written=WriteNew(temporary,std::span<const unsigned char>(output.pbData,output.cbData));
    LocalFree(output.pbData);
    if(!written)return false;
    if(!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temporary.c_str());return false;}
    return CheckBinding(path,identity);
}
inline std::optional<std::vector<int>> ReadAndVerify(const std::filesystem::path& dat,
    std::span<const unsigned char> publicKey,std::string_view token,std::string_view game) {
    const auto bytes=ReadBounded(dat,MaxFileSize);
    return bytes?Verify(*bytes,publicKey,token,game):std::nullopt;
}
// For independent owner provisioning; production builds may pass a pinned array
// to the overload above instead of reading a replaceable public key file.
inline std::optional<std::vector<int>> ReadAndVerify(const std::filesystem::path& dat,
    const std::filesystem::path& trustedPublicKey,std::string_view token,std::string_view game) {
    const auto key=ReadBounded(trustedPublicKey,PublicKeySize);
    return key?ReadAndVerify(dat,std::span<const unsigned char>(*key),token,game):std::nullopt;
}
}

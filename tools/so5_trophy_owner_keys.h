// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../launcher/achievement_signed_grant.h"
namespace So5TrophyGrant::Owner {
struct Secret {
    PrivateKey bytes{};
    ~Secret(){SecureZeroMemory(bytes.data(),bytes.size());}
    Secret()=default;
    Secret(const Secret&)=delete;
    Secret& operator=(const Secret&)=delete;
};
inline bool CreateKeyPair(PublicKey& publicKey,Secret& privateKey) {
    Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    Key key;
    ULONG n{};
    return alg.handle && BCryptGenerateKeyPair(alg.handle,&key.handle,256,0)>=0 &&
        BCryptFinalizeKeyPair(key.handle,0)>=0 &&
        BCryptExportKey(key.handle,nullptr,BCRYPT_ECCPUBLIC_BLOB,publicKey.data(),
            static_cast<ULONG>(publicKey.size()),&n,0)>=0 && n==publicKey.size() &&
        BCryptExportKey(key.handle,nullptr,BCRYPT_ECCPRIVATE_BLOB,privateKey.bytes.data(),
            static_cast<ULONG>(privateKey.bytes.size()),&n,0)>=0 && n==privateKey.bytes.size();
}
inline bool ExportPublic(const Secret& privateKey,PublicKey& publicKey) {
    Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    Key key;
    ULONG n{};
    return Import(alg,key,privateKey.bytes,true) &&
        BCryptExportKey(key.handle,nullptr,BCRYPT_ECCPUBLIC_BLOB,publicKey.data(),
            static_cast<ULONG>(publicKey.size()),&n,0)>=0 && n==publicKey.size();
}
inline std::optional<Bytes> Protect(const Secret& privateKey) {
    if(!KeyFormat(privateKey.bytes,true))return std::nullopt;
    DATA_BLOB input{static_cast<DWORD>(privateKey.bytes.size()),const_cast<BYTE*>(privateKey.bytes.data())};
    DATA_BLOB output{};
    if(!CryptProtectData(&input,L"SO5 local owner grant signer",nullptr,nullptr,nullptr,
        CRYPTPROTECT_UI_FORBIDDEN,&output))return std::nullopt;
    Bytes result(output.pbData,output.pbData+output.cbData);
    LocalFree(output.pbData);
    return result;
}
inline bool Unprotect(std::span<const unsigned char> protectedBytes,Secret& privateKey) {
    if(protectedBytes.empty()||protectedBytes.size()>8192)return false;
    DATA_BLOB input{static_cast<DWORD>(protectedBytes.size()),const_cast<BYTE*>(protectedBytes.data())};
    DATA_BLOB output{};
    if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,
        CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
    std::span<const unsigned char> raw(output.pbData,output.cbData);
    const bool valid=KeyFormat(raw,true);
    if(valid)std::copy(raw.begin(),raw.end(),privateKey.bytes.begin());
    SecureZeroMemory(output.pbData,output.cbData);
    LocalFree(output.pbData);
    return valid;
}
inline bool ReadPrivate(const std::filesystem::path& path,Secret& key) {
    const auto protectedBytes=ReadBounded(path,8192);
    return protectedBytes && Unprotect(*protectedBytes,key);
}
// Paths must be explicitly supplied by the owner. Never overwrite either file.
inline bool InitFiles(const std::filesystem::path& privatePath,const std::filesystem::path& publicPath) {
    std::error_code ec;
    if(privatePath.empty()||publicPath.empty()||std::filesystem::exists(privatePath,ec)||ec||
       std::filesystem::exists(publicPath,ec)||ec)return false;
    Secret secret;
    PublicKey publicKey{};
    if(!CreateKeyPair(publicKey,secret))return false;
    const auto protectedBytes=Protect(secret);
    if(!protectedBytes)return false;
    if(!WriteNew(privatePath,*protectedBytes))return false;
    // In case of partial failure the DPAPI-protected private file is retained;
    // --export-public recovers its public half without rekeying.
    return WriteNew(publicPath,publicKey);
}
}

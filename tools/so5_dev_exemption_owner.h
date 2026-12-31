// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "so5_trophy_owner_keys.h"
#include "../launcher/achievement_dev_exemption.h"

namespace So5DevExemption::Owner {
inline std::optional<Bytes> Issue(const Binding& binding,const So5TrophyGrant::Owner::Secret& secret) {
    Bytes body(Magic.begin(),Magic.end());
    body.insert(body.end(),binding.begin(),binding.end());
    std::array<unsigned char,32> digest{};
    if(!So5TrophyGrant::Hash(body,digest))return std::nullopt;
    So5TrophyGrant::Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    So5TrophyGrant::Key key;
    if(!So5TrophyGrant::Import(alg,key,secret.bytes,true))return std::nullopt;
    std::array<unsigned char,So5TrophyGrant::SignatureSize> sig{};
    ULONG n{};
    if(BCryptSignHash(key.handle,nullptr,digest.data(),digest.size(),sig.data(),sig.size(),&n,0)<0||
       n!=sig.size())return std::nullopt;
    body.insert(body.end(),sig.begin(),sig.end());
    Wipe wipeBody{body};
    DATA_BLOB input{static_cast<DWORD>(body.size()),body.data()},output{};
    if(!CryptProtectData(&input,L"SO5 local developer authorization",nullptr,nullptr,nullptr,
         CRYPTPROTECT_UI_FORBIDDEN,&output))return std::nullopt;
    Bytes result(output.pbData,output.pbData+output.cbData);
    LocalFree(output.pbData);
    if(result.empty()||result.size()>MaxProtectedSize)return std::nullopt;
    return result;
}
inline bool IssueForCurrentAccount(const std::filesystem::path& existingPrivateKey,
                                   const std::filesystem::path& newToken) {
    if(newToken.filename()!=L"HMV.token ID")return false;
    std::error_code ec;
    if(std::filesystem::exists(newToken,ec)||ec)return false;
    So5TrophyGrant::Owner::Secret secret;
    if(!So5TrophyGrant::Owner::ReadPrivate(existingPrivateKey,secret))return false;
    So5TrophyGrant::PublicKey publicKey{};
    if(!So5TrophyGrant::Owner::ExportPublic(secret,publicKey))return false;
    const auto binding=CurrentBinding();
    if(!binding)return false;
    const auto token=Issue(*binding,secret);
    return token && Matches(*token,publicKey,*binding) && So5TrophyGrant::WriteNew(newToken,*token);
}
}

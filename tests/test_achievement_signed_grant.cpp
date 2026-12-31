// SPDX-License-Identifier: GPL-2.0-or-later
#include "../tools/so5_trophy_owner_keys.h"
#include <cassert>
#include <numeric>
#include <iostream>

using namespace So5TrophyGrant;
int main() {
    constexpr std::string_view token="0123456789ABCDEFGHIJKLMNOPQRSTUV";
    constexpr std::string_view otherToken="1123456789ABCDEFGHIJKLMNOPQRSTUV";
    constexpr std::string_view game="CUSA03219";
    assert(InstallationValid(token));
    assert(!InstallationValid("0123")&&!InstallationValid("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA")&&
           !InstallationValid("00000000000000000000000000000000"));
    assert(!GameValid("CUSA00000")&&!GameValid("CUSA0321/"));
    Owner::Secret secret,wrongSecret;
    PublicKey key{},wrongKey{},exported{};
    assert(Owner::CreateKeyPair(key,secret)&&Owner::CreateKeyPair(wrongKey,wrongSecret));
    assert(KeyFormat(key,false)&&KeyFormat(secret.bytes,true));
    assert(Owner::ExportPublic(secret,exported)&&exported==key);
    const std::array<int,3> chosen={40,1,18};
    const std::vector<int> expected={1,18,40};
    const auto signedBlob=Sign(token,game,chosen,secret.bytes);
    assert(signedBlob&&signedBlob->size()==HeaderSize+chosen.size()+SignatureSize);
    assert(Verify(*signedBlob,key,token,game)==std::optional(expected));
    assert(!Verify(*signedBlob,key,otherToken,game));
    assert(!Verify(*signedBlob,key,token,"CUSA03246"));
    assert(!Verify(*signedBlob,wrongKey,token,game));
    assert(!Verify(*signedBlob,secret.bytes,token,game));
    for(size_t i=0;i<signedBlob->size();++i) {
        auto changed=*signedBlob;changed[i]^=1;
        assert(!Verify(changed,key,token,game));
    }
    for(size_t n=0;n<signedBlob->size();++n)
        assert(!Verify(std::span(*signedBlob).first(n),key,token,game));
    auto trailing=*signedBlob;trailing.push_back(0);
    assert(!Verify(trailing,key,token,game));
    assert(!Sign(token,game,std::array<int,1>{0},secret.bytes));
    assert(!Sign(token,game,std::array<int,1>{41},secret.bytes));
    assert(!Sign(token,game,std::array<int,2>{3,3},secret.bytes));
    assert(!Sign(token,game,std::span<const int>{},secret.bytes));
    std::vector<int> all(40);std::iota(all.begin(),all.end(),1);
    const auto full=Sign(token,game,all,secret.bytes);
    assert(full&&full->size()==MaxFileSize&&Verify(*full,key,token,game)==std::optional(all));
    const auto protectedKey=Owner::Protect(secret);
    assert(protectedKey&&*protectedKey!=Bytes(secret.bytes.begin(),secret.bytes.end()));
    Owner::Secret restored;
    assert(Owner::Unprotect(*protectedKey,restored)&&restored.bytes==secret.bytes);
    auto damaged=*protectedKey;damaged[damaged.size()/2]^=1;
    assert(!Owner::Unprotect(damaged,restored));
    auto root=std::filesystem::temp_directory_path()/
        ("so5-local-grant-fixture-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    assert(std::filesystem::create_directory(root));
    auto priv=root/L"fixture-private.dpapi",pub=root/L"fixture-public.key",dat=root/L"fixture-trophy.dat";
    assert(WriteNew(priv,*protectedKey)&&WriteNew(pub,key)&&WriteNew(dat,*signedBlob));
    assert(!WriteNew(pub,wrongKey)&&!WriteNew(dat,*full));
    assert(ReadAndVerify(dat,pub,token,game)==std::optional(expected));
    assert(ReadAndVerify(dat,std::span<const unsigned char>(key),token,game)==std::optional(expected));
    assert(Owner::ReadPrivate(priv,restored)&&restored.bytes==secret.bytes);
    assert(!Owner::InitFiles(priv,pub));
    assert(!ReadAndVerify(root/L"missing.dat",pub,token,game));
    assert(std::filesystem::remove(dat)&&std::filesystem::remove(pub)&&std::filesystem::remove(priv));
    // Exercise explicit owner provisioning only in a unique disposable fixture.
    assert(Owner::InitFiles(priv,pub)&&Owner::ReadPrivate(priv,restored));
    assert(Owner::ExportPublic(restored,exported));
    assert(ReadBounded(pub,PublicKeySize)==std::optional(Bytes(exported.begin(),exported.end())));
    assert(std::filesystem::remove(pub)&&std::filesystem::remove(priv)&&std::filesystem::remove(root));
    std::cout << "signed local grants: 40 IDs, tamper/truncation/target guards, DPAPI owner key, non-overwrite PASS\n";
}

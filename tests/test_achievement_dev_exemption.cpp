// SPDX-License-Identifier: GPL-2.0-or-later
#include "../tools/so5_dev_exemption_owner.h"
#include <cassert>
#include <iostream>

using namespace So5DevExemption;
static void AppendBoard(Bytes& table,std::string_view serial,unsigned char type=0x0A) {
    const unsigned char formatted[]={2,14,0,0,1,2,3,4,0,0,0,0,0,type};
    table.insert(table.end(),std::begin(formatted),std::end(formatted));
    for(std::string_view field:{"Fixture Vendor","Fixture Model","Fixture Rev"}) {
        table.insert(table.end(),field.begin(),field.end());table.push_back(0);
    }
    table.insert(table.end(),serial.begin(),serial.end());table.push_back(0);table.push_back(0);
}
static void End(Bytes& table) {table.insert(table.end(),{127,4,0xff,0xff,0,0});}

int main() {
    Bytes table;
    AppendBoard(table,"Fixture-ABC123");End(table);
    const auto board=BoardIdentity(table);assert(board);
    Bytes caseChanged;AppendBoard(caseChanged,"  fixture-abc123  ");End(caseChanged);
    assert(BoardIdentity(caseChanged)==board);
    Bytes bad;AppendBoard(bad,"TO BE FILLED BY O.E.M.");End(bad);
    assert(!BoardIdentity(bad));
    Bytes zero;AppendBoard(zero,"00000000");End(zero);assert(!BoardIdentity(zero));
    Bytes nonBoard;AppendBoard(nonBoard,"Fixture-ABC123",0x09);End(nonBoard);
    assert(!BoardIdentity(nonBoard));
    Bytes unknown;AppendBoard(unknown,"Fixture-ABC123",0x01);End(unknown);
    assert(BoardIdentity(unknown)==board);
    Bytes duplicate;AppendBoard(duplicate,"Fixture-ABC123");AppendBoard(duplicate,"Fixture-ABC123");End(duplicate);
    assert(BoardIdentity(duplicate)==board);
    Bytes ambiguous;AppendBoard(ambiguous,"Fixture-ABC123");AppendBoard(ambiguous,"Fixture-XYZ789");End(ambiguous);
    assert(!BoardIdentity(ambiguous));
    Bytes preferred;AppendBoard(preferred,"Fixture-XYZ789",0x01);AppendBoard(preferred,"Fixture-ABC123");End(preferred);
    assert(BoardIdentity(preferred)==board);
    Bytes noTerm;AppendBoard(noTerm,"Fixture-ABC123");noTerm.pop_back();assert(!BoardIdentity(noTerm));
    Bytes invalidLength=table;invalidLength[1]=0xff;assert(!BoardIdentity(invalidLength));
    constexpr std::array<unsigned char,12> alice={1,1,0,0,0,0,0,5,0,1,0,0},bob={1,1,0,0,0,0,0,5,0,2,0,0};
    const auto first=BindingDigest(alice,*board),otherAccount=BindingDigest(bob,*board);
    Bytes changed;AppendBoard(changed,"Fixture-XYZ789");End(changed);
    const auto otherBoard=BoardIdentity(changed);assert(otherBoard);
    const auto otherMachine=BindingDigest(alice,*otherBoard);
    assert(first&&otherAccount&&otherMachine&&first!=otherAccount&&first!=otherMachine);
    assert(BindingDigest(alice,*board)==first);
    assert(!BindingDigest({},*board)&&!BindingDigest(alice,{}));

    So5TrophyGrant::Owner::Secret secret,wrongSecret;
    So5TrophyGrant::PublicKey publicKey{},wrongPublic{};
    assert(So5TrophyGrant::Owner::CreateKeyPair(publicKey,secret));
    assert(So5TrophyGrant::Owner::CreateKeyPair(wrongPublic,wrongSecret));
    auto protectedToken=So5DevExemption::Owner::Issue(*first,secret);
    assert(protectedToken&&protectedToken->size()<=MaxProtectedSize);
    assert(Matches(*protectedToken,publicKey,*first));
    assert(!Matches(*protectedToken,publicKey,*otherMachine));
    assert(!Matches(*protectedToken,publicKey,*otherAccount));
    assert(!Matches(*protectedToken,wrongPublic,*first));
    assert(!Decode({},publicKey)&&!Decode(Bytes(MaxProtectedSize+1),publicKey));
    auto damaged=*protectedToken;damaged[damaged.size()/2]^=1;assert(!Decode(damaged,publicKey));

    // Inspect only this generated fixture's decrypted signed body for exhaustive tamper test.
    DATA_BLOB input{static_cast<DWORD>(protectedToken->size()),protectedToken->data()},plain{};
    assert(CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain));
    assert(plain.cbData==SignedSize);
    Bytes fixture(plain.pbData,plain.pbData+plain.cbData);
    SecureZeroMemory(plain.pbData,plain.cbData);LocalFree(plain.pbData);
    assert(VerifySigned(fixture,publicKey)==first);
    for(size_t i=0;i<fixture.size();++i) {
        Bytes tampered=fixture;tampered[i]^=1;assert(!VerifySigned(tampered,publicKey));
    }
    for(size_t i=0;i<fixture.size();++i)assert(!VerifySigned(std::span(fixture).first(i),publicKey));
    fixture.push_back(0);assert(!VerifySigned(fixture,publicKey));

    // Missing and invalid files must stop before any actual machine identifier read.
    const auto dir=std::filesystem::temp_directory_path()/
        ("so5-dev-exemption-fixture-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    assert(std::filesystem::create_directory(dir));
    const auto tokenPath=dir/L"HMV.token ID",wrongName=dir/L"HMV.token";
    assert(!IsAuthorized(tokenPath,publicKey));
    assert(So5TrophyGrant::WriteNew(tokenPath,damaged)&&So5TrophyGrant::WriteNew(wrongName,*protectedToken));
    assert(!IsAuthorized(tokenPath,publicKey)&&!IsAuthorized(wrongName,publicKey));
    assert(std::filesystem::remove(tokenPath)&&std::filesystem::remove(wrongName)&&std::filesystem::remove(dir));
    std::cout<<"developer fixture: SMBIOS parsing, SID/board binding, signature, DPAPI, missing/corrupt guards PASS\n";
}

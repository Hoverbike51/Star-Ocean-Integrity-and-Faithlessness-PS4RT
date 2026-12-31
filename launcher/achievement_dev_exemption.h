// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "achievement_signed_grant.h"
#include <cstdint>
#include <string>
#include <utility>

namespace So5DevExemption {
using So5TrophyGrant::Bytes;
using Binding = std::array<unsigned char,32>;
inline constexpr std::string_view Magic="SO5HMV01";
inline constexpr size_t BodySize=8+Binding{}.size();
inline constexpr size_t SignedSize=BodySize+So5TrophyGrant::SignatureSize;
inline constexpr size_t MaxProtectedSize=8192;
inline constexpr DWORD FirmwareProvider=(DWORD('R')<<24)|(DWORD('S')<<16)|(DWORD('M')<<8)|DWORD('B');

struct Wipe {
    Bytes& bytes;
    ~Wipe(){if(!bytes.empty())SecureZeroMemory(bytes.data(),bytes.size());}
};
struct TextWipe {
    std::string& value;
    ~TextWipe(){if(!value.empty())SecureZeroMemory(value.data(),value.size());}
};
struct Handle {
    HANDLE value{};
    ~Handle(){if(value && value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};

inline std::string Normalize(std::string_view value) {
    if(value.empty()||value.size()>256)return {};
    while(!value.empty()&&(value.front()==' '||value.front()=='\t'))value.remove_prefix(1);
    while(!value.empty()&&(value.back()==' '||value.back()=='\t'))value.remove_suffix(1);
    std::string result;
    result.reserve(value.size());
    for(unsigned char c:value) {
        if(c<32 || c>126)return {};
        if(c>='a'&&c<='z')c=static_cast<unsigned char>(c-'a'+'A');
        result.push_back(static_cast<char>(c));
    }
    return result;
}
inline bool UniqueEnough(std::string_view serial) {
    if(serial.size()<4)return false;
    constexpr std::string_view invalid[]={
        "DEFAULT STRING","UNKNOWN","NONE","N/A","NA","NULL","NOT SPECIFIED","NOT APPLICABLE",
        "TO BE FILLED BY O.E.M.","TO BE FILLED BY OEM","SYSTEM SERIAL NUMBER","SERIAL NUMBER",
        "123456789","1234567890","0123456789","12345678","INVALID","UNSPECIFIED",
        "NOT AVAILABLE","NO SERIAL NUMBER","BASE BOARD SERIAL NUMBER"
    };
    if(std::find(std::begin(invalid),std::end(invalid),serial)!=std::end(invalid))return false;
    if(serial.find("TO BE FILLED")!=serial.npos || serial.find("DEFAULT")!=serial.npos)return false;
    constexpr std::string_view repeated="0F -_";
    if(serial.find_first_not_of(repeated)==serial.npos)return false;
    return std::any_of(serial.begin()+1,serial.end(),[&](char c){return c!=serial.front();});
}
// Input is only the bounded SMBIOS table, not a string dump. Use a single unambiguous,
// valid motherboard Type 2; ignore chassis/add-in boards if a motherboard is identified.
inline std::optional<Bytes> BoardIdentity(std::span<const unsigned char> table) {
    Bytes primary,other;
    Wipe wipePrimary{primary},wipeOther{other};
    bool primaryAmbiguous=false,otherAmbiguous=false;
    size_t cursor=0;
    while(cursor<table.size()) {
        if(table.size()-cursor<4)return std::nullopt;
        const auto type=table[cursor],length=table[cursor+1];
        if(length<4||length>table.size()-cursor)return std::nullopt;
        const size_t stringBegin=cursor+length;
        size_t stringEnd=stringBegin;
        while(stringEnd+1<table.size() && (table[stringEnd]||table[stringEnd+1]))++stringEnd;
        if(stringEnd+1>=table.size())return std::nullopt;
        if(type==2 && length>=8) {
            auto field=[&](size_t offset)->std::string {
                const auto index=table[cursor+offset];
                if(!index)return {};
                size_t at=stringBegin;
                for(unsigned n=1;n<=index && at<stringEnd;++n) {
                    size_t end=at;
                    while(end<stringEnd && table[end])++end;
                    if(n==index)return Normalize(std::string_view(reinterpret_cast<const char*>(table.data()+at),end-at));
                    at=end+1;
                }
                return {};
            };
            auto maker=field(4),product=field(5),serial=field(7);
            TextWipe wm{maker},wp{product},ws{serial};
            if(UniqueEnough(serial)) {
                Bytes candidate;
                Wipe wc{candidate};
                auto append=[&](std::string_view v){
                    // Fixed-width length framing prevents concatenation ambiguity.
                    candidate.push_back(static_cast<unsigned char>(v.size()>>8));
                    candidate.push_back(static_cast<unsigned char>(v.size()));
                    candidate.insert(candidate.end(),v.begin(),v.end());
                };
                append(maker);append(product);append(serial);
                bool isMotherboard=length>=14 && table[cursor+13]==0x0A;
                // Old firmware may omit the type field. Explicit non-motherboard type is not accepted.
                bool typeUnknown=length<14 || table[cursor+13]==0x01 || table[cursor+13]==0x02;
                if(isMotherboard||typeUnknown) {
                    auto& target=isMotherboard?primary:other;
                    auto& ambiguous=isMotherboard?primaryAmbiguous:otherAmbiguous;
                    if(target.empty())target=candidate;
                    else if(target!=candidate)ambiguous=true;
                }
            }
        }
        cursor=stringEnd+2;
        if(type==127)break;
    }
    if(!primary.empty()&&!primaryAmbiguous)return Bytes(primary);
    if(primaryAmbiguous)return std::nullopt;
    if(!other.empty()&&!otherAmbiguous)return Bytes(other);
    return std::nullopt;
}
// SHA-256 over an explicit domain and two length-prefixed components; never persist raw identifiers.
inline std::optional<Binding> BindingDigest(std::span<const unsigned char> account,
                                           std::span<const unsigned char> board) {
    if(account.empty()||account.size()>1024||board.empty()||board.size()>1024)return std::nullopt;
    So5TrophyGrant::Algorithm alg(BCRYPT_SHA256_ALGORITHM);
    if(!alg.handle)return std::nullopt;
    DWORD length{},n{};
    if(BCryptGetProperty(alg.handle,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&length),
         sizeof(length),&n,0)<0||!length||length>65536)return std::nullopt;
    Bytes object(length);
    Wipe wipeObject{object};
    BCRYPT_HASH_HANDLE hash{};
    if(BCryptCreateHash(alg.handle,&hash,object.data(),length,nullptr,0,0)<0)return std::nullopt;
    constexpr std::string_view domain="SO5/LOCAL/DEVELOPER/BINDING/V1";
    auto add=[&](std::span<const unsigned char> bytes) {
        const ULONG len=static_cast<ULONG>(bytes.size());
        unsigned char frame[4]={static_cast<unsigned char>(len>>24),static_cast<unsigned char>(len>>16),
                                 static_cast<unsigned char>(len>>8),static_cast<unsigned char>(len)};
        return BCryptHashData(hash,frame,4,0)>=0 &&
               BCryptHashData(hash,const_cast<PUCHAR>(bytes.data()),len,0)>=0;
    };
    Binding digest{};
    const auto domainBytes=std::span<const unsigned char>(reinterpret_cast<const unsigned char*>(domain.data()),domain.size());
    bool ok=add(domainBytes)&&add(account)&&add(board)&&BCryptFinishHash(hash,digest.data(),digest.size(),0)>=0;
    BCryptDestroyHash(hash);
    return ok?std::optional(digest):std::nullopt;
}
inline std::optional<Binding> CurrentBinding() {
    // No network access, service installation, registry search, or elevated process.
    // The returned SHA-256 binding is the only persistent machine-related value.
    Handle token;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.value))return std::nullopt;
    DWORD needed{};
    GetTokenInformation(token.value,TokenUser,nullptr,0,&needed);
    if(needed<sizeof(TOKEN_USER)||needed>8192)return std::nullopt;
    Bytes account(needed);
    Wipe wipeAccount{account};
    if(!GetTokenInformation(token.value,TokenUser,account.data(),needed,&needed))return std::nullopt;
    auto* user=reinterpret_cast<TOKEN_USER*>(account.data());
    if(!IsValidSid(user->User.Sid))return std::nullopt;
    const auto sid=std::span<const unsigned char>(static_cast<const unsigned char*>(user->User.Sid),
        GetLengthSid(user->User.Sid));
    const UINT size=GetSystemFirmwareTable(FirmwareProvider,0,nullptr,0);
    if(size<12||size>1024*1024)return std::nullopt;
    Bytes raw(size);
    Wipe wipeRaw{raw};
    if(GetSystemFirmwareTable(FirmwareProvider,0,raw.data(),size)!=size)return std::nullopt;
    // RawSMBIOSData: four version bytes, little-endian table length, then records.
    const uint32_t length=uint32_t(raw[4])|(uint32_t(raw[5])<<8)|(uint32_t(raw[6])<<16)|(uint32_t(raw[7])<<24);
    if(length!=size-8)return std::nullopt;
    auto board=BoardIdentity(std::span<const unsigned char>(raw).subspan(8,length));
    if(!board)return std::nullopt;
    Wipe wipeBoard{*board};
    return BindingDigest(sid,*board);
}
inline std::optional<Binding> VerifySigned(std::span<const unsigned char> plain,
                                           std::span<const unsigned char> publicKey) {
    if(plain.size()!=SignedSize||std::memcmp(plain.data(),Magic.data(),Magic.size()))return std::nullopt;
    std::array<unsigned char,32> digest{};
    So5TrophyGrant::Algorithm alg(BCRYPT_ECDSA_P256_ALGORITHM);
    So5TrophyGrant::Key key;
    if(!So5TrophyGrant::Import(alg,key,publicKey,false)||
       !So5TrophyGrant::Hash(plain.first(BodySize),digest)||
       BCryptVerifySignature(key.handle,nullptr,digest.data(),digest.size(),
           const_cast<PUCHAR>(plain.data()+BodySize),So5TrophyGrant::SignatureSize,0)<0)return std::nullopt;
    Binding binding{};
    std::copy_n(plain.begin()+Magic.size(),binding.size(),binding.begin());
    return binding;
}
inline std::optional<Binding> Decode(std::span<const unsigned char> protectedBytes,
                                     std::span<const unsigned char> publicKey) {
    if(protectedBytes.empty()||protectedBytes.size()>MaxProtectedSize)return std::nullopt;
    DATA_BLOB input{static_cast<DWORD>(protectedBytes.size()),const_cast<BYTE*>(protectedBytes.data())};
    DATA_BLOB output{};
    if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))
        return std::nullopt;
    auto result=VerifySigned(std::span<const unsigned char>(output.pbData,output.cbData),publicKey);
    SecureZeroMemory(output.pbData,output.cbData);
    LocalFree(output.pbData);
    return result;
}
inline bool Matches(std::span<const unsigned char> protectedBytes,
                    std::span<const unsigned char> publicKey,const Binding& current) {
    auto signedBinding=Decode(protectedBytes,publicKey);
    return signedBinding && *signedBinding==current;
}
inline bool IsAuthorized(const std::filesystem::path& tokenPath,
                          std::span<const unsigned char> publicKey) {
    if(tokenPath.filename()!=L"HMV.token ID")return false;
    auto bytes=So5TrophyGrant::ReadBounded(tokenPath,MaxProtectedSize);
    if(!bytes)return false;
    // Verify owner signature before reading any hardware/account identity.
    auto signedBinding=Decode(*bytes,publicKey);
    if(!signedBinding)return false;
    const auto current=CurrentBinding();
    return current&&*current==*signedBinding;
}
inline bool IsAuthorized(const std::filesystem::path& tokenPath,
                          const std::filesystem::path& trustedPublicKey) {
    auto key=So5TrophyGrant::ReadBounded(trustedPublicKey,So5TrophyGrant::PublicKeySize);
    return key&&IsAuthorized(tokenPath,std::span<const unsigned char>(*key));
}
}

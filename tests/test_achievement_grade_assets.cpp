// SPDX-License-Identifier: GPL-2.0-or-later
#include "../launcher/achievement_grade_assets.h"
#include <iostream>

using namespace So5GradeAssets;
namespace {
int failures=0;
void Check(bool condition,const char* label){
    if(!condition){std::cerr<<"FAIL: "<<label<<"\n";++failures;}
}
void Put32(std::vector<unsigned char>& b,uint32_t v){
    for(int i=3;i>=0;--i)b.push_back(static_cast<unsigned char>(v>>(8*i)));
}
void Chunk(std::vector<unsigned char>& b,const char* type,const std::vector<unsigned char>& data){
    Put32(b,uint32_t(data.size()));
    const auto offset=b.size();
    b.insert(b.end(),type,type+4);
    b.insert(b.end(),data.begin(),data.end());
    Put32(b,Detail::Crc(b.data()+offset,4+data.size()));
}
// Valid 1x1 RGBA PNG: a single uncompressed DEFLATE block, with Adler32 and PNG CRCs.
std::vector<unsigned char> Png(uint32_t width=1){
    std::vector<unsigned char> b={137,80,78,71,13,10,26,10};
    std::vector<unsigned char> header;
    Put32(header,width);Put32(header,1);
    header.insert(header.end(),{8,6,0,0,0});
    Chunk(b,"IHDR",header);
    std::vector<unsigned char> raw={0,0xa0,0xb0,0xc0,0xff};
    std::vector<unsigned char> zlib={0x78,0x01,0x01,5,0,250,255};
    zlib.insert(zlib.end(),raw.begin(),raw.end());
    uint32_t a=1,c=0;
    for(const auto v:raw){a=(a+v)%65521;c=(c+a)%65521;}
    Put32(zlib,(c<<16)|a);
    Chunk(b,"IDAT",zlib);Chunk(b,"IEND",{});return b;
}
bool Write(const fs::path& destination,const std::vector<unsigned char>& bytes){
    std::ofstream out(destination,std::ios::binary);
    return bool(out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size())));
}
bool NoStages(const fs::path& shared){
    std::error_code ec;
    const auto root=TrophyRoot(shared);
    if(!fs::exists(root,ec))return !ec;
    for(const auto& item:fs::recursive_directory_iterator(root,ec)){
        if(item.path().filename().wstring().starts_with(L".so5-grade-stage-")||
           item.path().filename().wstring().starts_with(L".so5-verified-stage")||
           item.path().filename().wstring().starts_with(L".so5-asset-rollback")||
           item.path().filename().wstring().starts_with(L".so5-preserved-assets"))return false;
    }
    return !ec;
}
}
int main(int argc,char** argv){
    if(argc>4 || (argc==4&&std::string(argv[2])!="--local")){std::cerr<<"usage: test_achievement_grade_assets [fresh-qa-directory] [--network | --local trophy-root]\n";return 2;}
    const fs::path qa=argc>=2?fs::absolute(argv[1]):fs::temp_directory_path()/("so5-grade-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    std::error_code ec;
    if(!fs::create_directory(qa,ec)||ec){std::cerr<<"QA destination must be new.\n";return 2;}
    // Public download anchor must be unique and account for HTML comments/raw text.
    const std::string modernUrl="https://download42.mediafire.com/abcDEF0123_-token/jvote1lpt0ob00w/Trophy_icons_modern.zip";
    const std::string legacyUrl="https://download157.mediafire.com/abcDEF0987-token/hazqxlgrbhhlsei/Trophy_icons_Legacy.zip";
    const auto anchor=[](const std::string& url){return "<a class='input' HREF=\""+url+"\" id='downloadButton'>DOWNLOAD</a>";};
    const auto modern=Detail::PublicMediaFireDownload("<!--"+anchor(legacyUrl)+"--><script>"+anchor(legacyUrl)+"</script><a href='https://invalid.example/'>DOWNLOAD FASTER NOW</a>"+anchor(modernUrl),Style::Modern);
    Check(modern&&modern->host==L"download42.mediafire.com"&&modern->path==L"/abcDEF0123_-token/jvote1lpt0ob00w/Trophy_icons_modern.zip","resolve public modern anchor, ignore comments/scripts/ads");
    Check(bool(Detail::PublicMediaFireDownload("<A ID=\"downloadButton\" href='"+legacyUrl+"'>DOWNLOAD</A>",Style::Legacy)),"resolve public legacy anchor, attribute case/order");
    Check(!Detail::PublicMediaFireDownload(anchor(modernUrl)+anchor(modernUrl),Style::Modern),"ambiguous button rejected");
    Check(!Detail::PublicMediaFireDownload(anchor(legacyUrl),Style::Modern),"wrong title/file rejected");
    const std::string v4="https://download42.mediafire.com/tokenABC/s3uxdcynmlxpadh/V4_Trophy_SFX.zip";
    const std::string v5="https://download157.mediafire.com/tokenDEF/k9xnmgtgy42jmdo/V5_Trophy_SFX.zip";
    Check(bool(Detail::PublicMediaFireDownload(anchor(v4),Style::Legacy,true)),"resolve stable legacy sound pack");
    Check(bool(Detail::PublicMediaFireDownload(anchor(v5),Style::Modern,true)),"resolve stable modern sound pack");
    Check(!Detail::PublicMediaFireDownload(anchor(v5),Style::Legacy,true),"reject swapped sound theme");
    Check(!Detail::PublicMediaFireDownload(anchor(v5),Style::Modern)&&
          !Detail::PublicMediaFireDownload(anchor(modernUrl),Style::Modern,true),"reject crossing sound and icon archives");
    Check(!Detail::PublicMediaFireDownload("<a hidden id='downloadButton' href='"+modernUrl+"'>DOWNLOAD</a>",Style::Modern),"hidden anchor rejected");
    Check(!Detail::PublicMediaFireDownload("<a aria-disabled='true' id='downloadButton' href='"+modernUrl+"'>DOWNLOAD</a>",Style::Modern),"disabled anchor rejected");
    Check(!Detail::PublicMediaFireDownload("<a id='downloadButton' href='"+modernUrl+"' href='"+modernUrl+"'>DOWNLOAD</a>",Style::Modern),"duplicate href rejected");
    Check(!Detail::PublicMediaFireDownload("<script>"+anchor(modernUrl)+"</script><form id='challenge'></form>",Style::Modern),"manual verification page not bypassed");
    Check(!Detail::PublicMediaFireDownload(std::string(Detail::MaxMediaFirePageBytes+1,' '),Style::Modern),"page size bounded");
    for(const auto& badUrl:{
        "http://download42.mediafire.com/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip",
        "https://download42.mediafire.com.evil.example/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip",
        "https://download42.mediafire.com@evil.example/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip",
        "https://download42.mediafire.com:443/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip",
        "https://download42.mediafire.com/token%2f123/jvote1lpt0ob00w/Trophy_icons_modern.zip",
        "https://download42.mediafire.com/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip?redirect=https://evil.example",
        "https://download42.mediafire.com/token123/jvote1lpt0ob00w/Trophy_icons_modern.zip#fragment",
        "https://download42.mediafire.com/token123/jvote1lpt0ob00w/PS5_Trophy_SFX.zip",
        "https://download42.mediafire.com/token123/../jvote1lpt0ob00w/Trophy_icons_modern.zip"})
        Check(!Detail::CheckedMediaFireAddress(badUrl,Style::Modern),"unapproved endpoint rejected");
    const auto png=Png();
    Check(Detail::PngValid(png),"valid PNG");
    auto corrupt=png;corrupt[45]^=1;
    Check(!Detail::PngValid(corrupt),"reject bad chunk CRC");
    Check(!Detail::PngValid(Png(2049)),"reject excessive width");
    auto truncated=png;truncated.pop_back();
    Check(!Detail::PngValid(truncated),"reject truncated IEND");
    auto trailing=png;trailing.push_back(1);
    Check(!Detail::PngValid(trailing),"reject trailing unvalidated content");
    Check(!Detail::PngValid(std::vector<unsigned char>{60,104,116,109,108,62}),"reject HTML response");
    Check(PathFor(qa,Style::Modern,'P')==Folder(qa,Style::Modern)/L"platinum.png","platinum path");
    Check(PathFor(qa,Style::Legacy,'G',true)==Folder(qa,Style::Legacy)/L"hidden.png","concealed path");
    Check(PathFor(qa,Style::Legacy,'?',false).empty(),"unknown grade rejected");
    Check(Folder(qa,Style::Modern)==qa/L"PS_Trophy/Modern/arts" &&
          Folder(qa,Style::Legacy)==qa/L"PS_Trophy/Legacy/arts" &&
          SoundPath(qa,Style::Modern)==qa/L"PS_Trophy/Modern/sfx/modern.wav" &&
          SoundPath(qa,Style::Legacy)==qa/L"PS_Trophy/Legacy/sfx/legacy.wav" &&
          ArchiveFolder(qa)==qa/L"PS_Trophy/Archives","separate theme folders, unchanged archive folder");
    Check(std::wstring(FallbackUrl(Style::Legacy)).find(L"hazqxlgrbhhlsei")!=std::wstring::npos,"legacy fallback");
    Check(std::wstring(FallbackUrl(Style::Modern)).find(L"jvote1lpt0ob00w")!=std::wstring::npos,"modern fallback");
    int fetches=0;
    const auto good=[&](Style,unsigned,std::vector<unsigned char>& bytes,const Progress&){
        ++fetches;bytes=png;return Result{true,false,{}};
    };
    const auto failure=[&](Style,unsigned index,std::vector<unsigned char>& bytes,const Progress&){
        if(index==2)return Result{false,false,L"simulated HTTP failure"};
        bytes=png;return Result{true,false,{}};
    };
    const auto failDir=qa/"failed";
    auto failed=Detail::Install(failDir,Style::Modern,{},failure);
    Check(!failed.ok&&!failed.cancelled,"HTTP failure returned");
    Check(!fs::exists(Folder(failDir,Style::Modern))&&NoStages(failDir),"failure publishes nothing");
    const auto cancelDir=qa/"cancelled";
    const auto cancel=Detail::Install(cancelDir,Style::Modern,[](unsigned done,unsigned total){
        return total==5&&done<3;
    },good);
    Check(!cancel.ok&&cancel.cancelled&&!fs::exists(Folder(cancelDir,Style::Modern))&&NoStages(cancelDir),"cancel no partial pack");
    const auto shared=qa/"success";
    fetches=0;std::vector<unsigned> progress;
    const auto success=Detail::Install(shared,Style::Modern,[&](unsigned done,unsigned total){
        if(total!=5)return false;progress.push_back(done);return true;
    },good);
    Check(success.ok&&fetches==5&&Detail::CompleteFolder(Folder(shared,Style::Modern))&&!PackReady(shared,Style::Modern)&&NoStages(shared),"complete pack published");
    Check(progress.back()==5&&std::is_sorted(progress.begin(),progress.end()),"accurate bounded progress");
    fetches=0;
    const auto already=Detail::Install(shared,Style::Modern,{},good);
    Check(already.ok&&fetches==0,"complete pack kept, no network");
    const auto legacy=Folder(shared,Style::Legacy);
    fs::create_directories(legacy,ec);
    Check(!ec&&Write(legacy/"owner-file.png",png),"manual unrelated fixture");
    auto preserved=Detail::Install(shared,Style::Legacy,{},good);
    Check(!preserved.ok&&IsValidPng(legacy/"owner-file.png")&&!PackReady(shared,Style::Legacy)&&fetches==0,"partial manual folder preserved");
    const auto empty=qa/"empty";
    fs::create_directories(Folder(empty,Style::Legacy),ec);
    const auto emptyResult=Detail::Install(empty,Style::Legacy,{},good);
    Check(emptyResult.ok&&Detail::CompleteFolder(Folder(empty,Style::Legacy))&&!PackReady(empty,Style::Legacy)&&NoStages(empty),"empty placeholder upgraded transactionally");
    const auto invalid=qa/"invalid";
    auto invalidResult=Detail::Install(invalid,Style::Modern,{},[&](Style,unsigned,std::vector<unsigned char>& bytes,const Progress&){
        bytes=corrupt;return Result{true,false,{}};
    });
    Check(!invalidResult.ok&&!fs::exists(Folder(invalid,Style::Modern))&&NoStages(invalid),"invalid staged content rejected");
    // Persistent quota is independent of the pack/cache tree; five successes then 24 hours.
    const auto quotaDir=qa/"quota";
    fs::create_directory(quotaDir,ec);
    Secure::Quota q;
    const auto now=Secure::UtcSeconds();
    for(unsigned i=0;i<NetworkPackLimit;++i)Check(Secure::RecordSuccess(q,now),"record successful acquisition");
    Check(q.successes==5&&Secure::Remaining(q,now)==CooldownSeconds,"fifth success starts cooldown");
    Check(!Secure::RecordSuccess(q,now+1),"sixth acquisition guarded");
    Check(Secure::Remaining(q,now-1)==CooldownSeconds,"clock rollback fails closed");
    Check(Secure::WriteQuota(quotaDir,q),"quota persisted");
    const auto readQuota=Secure::ReadQuota(quotaDir);
    Check(readQuota&&readQuota->successes==5&&readQuota->blocked_until==q.blocked_until,"quota state readback");
    Check(CooldownRemainingSeconds(quotaDir)>0&&!CooldownRemainingSeconds(quotaDir,true),"developer exemption is explicit");
    Check(!fs::exists(TrophyRoot(quotaDir)),"quota outside pack/cache tree");
    {
        Secure::QuotaLock first(quotaDir),second(quotaDir);
        Check(bool(first)&&!bool(second),"exclusive acquisition lock");
    }
    Check(Secure::RecordSuccess(q,now+CooldownSeconds)&&q.successes==1&&q.blocked_until==0,"expiry resets success cycle");
    const auto badQuota=qa/"bad-quota";fs::create_directory(badQuota,ec);
    Check(Write(Secure::QuotaPath(badQuota),std::vector<unsigned char>{'b','a','d'}),"corrupt quota fixture");
    Check(!Secure::ReadQuota(badQuota)&&CooldownRemainingSeconds(badQuota)==CooldownSeconds,"corrupt quota fails closed");
    std::cout<<"offline checks: "<<(failures==0?"PASS":"FAIL")<<"\n";
    if(argc==3&&std::string(argv[2])=="--network"){
        const auto network=qa/"network";
        for(const auto style:{Style::Modern,Style::Legacy}){
            const auto icons=DownloadPack(network,style);
            const auto sounds=DownloadSoundPack(network,style);
            std::wcout<<(style==Style::Modern?L"Modern":L"Legacy")<<L" icons: "<<icons.detail
                      <<L"\nSFX: "<<sounds.detail<<L"\n";
            Check(icons.ok&&icons.network_acquired&&PackReady(network,style),"actual HTTPS icon ZIP");
            Check(sounds.ok&&sounds.network_acquired&&SoundReady(network,style)&&NoStages(network),"actual HTTPS SFX ZIP");
            Check(bool(Secure::ReadArchive(SoundArchivePath(network,style),Secure::ArchiveSpec(style,true))),"verified SFX archive retained");
            fs::rename(ThemeFolder(network,style),qa/(style==Style::Modern?"modern-original":"legacy-original"),ec);
            Check(!ec,"simulate missing active files in QA");
            const auto restored=DownloadSoundPack(network,style);
            const auto restoredIcons=DownloadPack(network,style);
            Check(restored.ok&&!restored.network_acquired&&SoundReady(network,style)&&
                  restoredIcons.ok&&!restoredIcons.network_acquired&&PackReady(network,style),"restore both archives without network");
        }
        const auto networkQuota=Secure::ReadQuota(network);
        Check(networkQuota&&networkQuota->successes==4,"only four verified network transfers counted");
    }
    if(argc==4&&std::string(argv[2])=="--local"){
        const fs::path source=fs::absolute(argv[3]);
        const auto local=qa/"local";
        const auto fixtureSoundSpec=[&](Style style)->const Secure::Archive& {
            const auto& current=Secure::ArchiveSpec(style,true);
            return fs::exists(source/"SFX"/current.name)?current:Secure::PreviousSoundArchive(style);
        };
        for(const auto style:{Style::Modern,Style::Legacy}){
            const auto iconZip=source/"ICONS"/(style==Style::Modern?L"Trophy_icons_2023.zip":Secure::ArchiveSpec(style,false).name);
            const auto& soundSpec=fixtureSoundSpec(style);
            const auto soundZip=source/"SFX"/soundSpec.name;
            const auto icons=ImportIconArchive(local,style,iconZip);
            const auto sounds=ImportSoundArchive(local,style,soundZip);
            Check(icons.ok&&PackReady(local,style)&&sounds.ok&&SoundReady(local,style),"approved ZIP import");
            Check(bool(Secure::ReadArchive(IconArchivePath(local,style),Secure::ArchiveSpec(style,false)))&&
                  bool(Secure::ReadArchive(ArchiveFolder(local)/soundSpec.name,soundSpec)),"exact original archives cached");
            const auto iconRaw=Secure::ReadArchive(iconZip,Secure::ArchiveSpec(style,false));
            if(iconRaw){
                auto bad=*iconRaw;bad.back()^=1;
                const auto corruptZip=qa/(style==Style::Modern?"wrong-modern.zip":"wrong-legacy.zip");
                Check(Write(corruptZip,bad),"corrupt archive fixture");
                Check(!ImportIconArchive(qa/"wrong",style,corruptZip).ok&&!PackReady(qa/"wrong",style),
                      "wrong archive hash rejected before extraction");
            } else Check(false,"authorized icon ZIP read");
        }
        // A primary archive acquisition uses exact verified ZIP bytes, one quota slot,
        // no duplicate cache, no SFX, and an explicit secondary mirror only.
        const auto zip=Secure::ReadArchive(source/"ICONS"/L"Trophy_icons_2023.zip",Secure::ModernIconZip);
        const auto extracted=zip?Secure::Extract(*zip,Style::Modern,Secure::ModernIconZip):std::nullopt;
        if(zip&&extracted){
            const auto acquisition=qa/"mock-acquisition";
            unsigned zipCalls=0,pngCalls=0;
            auto fetchZip=[&](Style,size_t,Secure::Bytes& out,const Progress&){++zipCalls;out=*zip;return Result{true,false,{}};};
            auto fetchPng=[&](Style,unsigned i,Secure::Bytes& out,const Progress&){++pngCalls;out=*(*extracted)[i];return Result{true,false,{}};};
            auto invalidZip=[&](Style,size_t,Secure::Bytes& out,const Progress&){++zipCalls;out=*zip;out.back()^=1;return Result{true,false,{}};};
            const auto bad=Secure::AcquireIcons(acquisition,Style::Modern,{},false,false,invalidZip,fetchPng);
            Check(!bad.ok&&bad.source_unavailable&&!bad.network_acquired&&pngCalls==0&&!fs::exists(Secure::QuotaPath(acquisition)),"bad primary ZIP does not silently use secondary mirror or charge quota");
            const auto primary=Secure::AcquireIcons(acquisition,Style::Modern,{},false,false,fetchZip,fetchPng);
            Check(primary.ok&&primary.network_acquired&&zipCalls==2&&pngCalls==0&&PackReady(acquisition,Style::Modern)&&!SoundReady(acquisition,Style::Modern)&&!fs::exists(CacheFolder(acquisition,Style::Modern)),"primary exact ZIP network workflow");
            const auto q1=Secure::ReadQuota(acquisition);
            Check(q1&&q1->successes==1&&bool(Secure::ReadArchive(IconArchivePath(acquisition,Style::Modern),Secure::ModernIconZip)),"one quota success and canonical ZIP retained");
            const auto cache=CacheFolder(acquisition,Style::Modern);
            Check(Secure::Publish(cache,Style::Modern,*extracted).ok,"legacy duplicate loose cache fixture");
            Check(Write(cache/L"unrelated.txt",Secure::Bytes{'a'}),"unexpected cache file fixture");
            fs::rename(Folder(acquisition,Style::Modern),qa/"mock-original",ec);
            const auto restored=Secure::AcquireIcons(acquisition,Style::Modern,{},false,false,fetchZip,fetchPng);
            Check(!ec&&restored.ok&&!restored.network_acquired&&zipCalls==2&&pngCalls==0&&fs::exists(cache/L"unrelated.txt")&&!fs::exists(cache/L"platinum.png"),"archive preference and exact-only duplicate cache cleanup");
            const auto q2=Secure::ReadQuota(acquisition);
            Check(q2&&q2->successes==1,"restore from ZIP free");
            fs::rename(Folder(acquisition,Style::Modern),qa/"mock-restored",ec);
            Check(!ec&&Write(IconArchivePath(acquisition,Style::Modern),Secure::Bytes{'b','a','d'}),"corrupt original ZIP before redownload");
            const auto redownload=Secure::AcquireIcons(acquisition,Style::Modern,{},false,false,fetchZip,fetchPng);
            Check(redownload.ok&&redownload.network_acquired&&zipCalls==3&&pngCalls==0&&PackReady(acquisition,Style::Modern)&&fs::exists(cache/L"unrelated.txt"),"corrupt ZIP replaced by one verified primary acquisition; unrelated cache preserved");
            auto q3=Secure::ReadQuota(acquisition);
            Check(q3&&q3->successes==2,"successful redownload charged once");
            const auto alias=qa/"old-archive-alias";
            fs::create_directories(ArchiveFolder(alias),ec);
            Check(Write(ArchiveFolder(alias)/L"Trophy_icons_2023.zip",*zip),"old 2023 ZIP alias fixture");
            Check(DownloadPack(alias,Style::Modern).ok&&fs::exists(ArchiveFolder(alias)/L"Trophy_icons_2023.zip")&&fs::exists(IconArchivePath(alias,Style::Modern))&&!fs::exists(CacheFolder(alias,Style::Modern)),"old archive alias migrated non-destructively");
            const auto mirror=qa/"mock-secondary";
            const auto secondary=Secure::AcquireIcons(mirror,Style::Modern,{},false,true,fetchZip,fetchPng);
            Check(secondary.ok&&secondary.network_acquired&&zipCalls==3&&pngCalls==5&&PackReady(mirror,Style::Modern)&&fs::exists(CacheFolder(mirror,Style::Modern))&&!fs::exists(IconArchivePath(mirror,Style::Modern)),"explicit PNG secondary cache");
        }else Check(false,"mock primary source");
        // Repair corrupt known icons from the verified ZIP while leaving the SFX folder intact.
        const auto repairStyle=Style::Modern;
        const auto repairFolder=Folder(local,repairStyle);
        const auto corruptPng=repairFolder/L"bronze.png";
        const std::vector<unsigned char> corruptAsset={'b','a','d'};
        Check(Write(corruptPng,corruptAsset)&&!PackReady(local,repairStyle),"known corrupt icon fixture");
        const auto repaired=DownloadPack(local,repairStyle);
        Check(repaired.ok&&!repaired.network_acquired&&PackReady(local,repairStyle)&&SoundReady(local,repairStyle),
              "corrupt icon repaired from exact cached archive");
        Check(NoStages(local),"successful repair leaves no rollback folder");
        const auto archivePath=IconArchivePath(local,repairStyle);
        Check(Write(archivePath,corruptAsset),"known corrupt cached ZIP fixture");
        const auto exactSource=source/"ICONS"/L"Trophy_icons_2023.zip";
        Check(ImportIconArchive(local,repairStyle,exactSource).ok&&
              bool(Secure::ReadArchive(archivePath,Secure::ArchiveSpec(repairStyle,false))),"exact cache repair");
        bool preservedZip=false;
        for(const auto& item:fs::directory_iterator(ArchiveFolder(local),ec)){
            if(!item.path().filename().wstring().starts_with(L".so5-preserved-archive-"))continue;
            const auto raw=Secure::ReadExact(item.path(),corruptAsset.size());
            preservedZip |= raw && *raw==corruptAsset;
        }
        Check(preservedZip,"corrupt original ZIP quarantined");
        // Unknown files stay in place even during repair.
        const auto unrelated=repairFolder/L"owner-test.txt";
        Check(Write(unrelated,corruptAsset)&&Write(corruptPng,corruptAsset),"unrelated fixture");
        Check(!DownloadPack(local,repairStyle).ok && bool(Secure::ReadExact(unrelated,corruptAsset.size())),
              "unrelated file preserved and online acquisition blocked");
        const auto preservedUnrelated=qa/L"preserved-owner-test.txt";
        fs::rename(unrelated,preservedUnrelated,ec);
        Check(!ec&&DownloadPack(local,repairStyle).ok&&PackReady(local,repairStyle),"repair after manual unrelated move");
        // Move only our created fixture style directories; exact caches reinstall without
        // consuming the persisted network quota even while cooldown is active.
        Secure::Quota blocked;
        for(unsigned i=0;i<NetworkPackLimit;++i)Check(Secure::RecordSuccess(blocked,now),"local cooldown setup");
        Check(Secure::WriteQuota(local,blocked),"local cooldown persisted");
        for(const auto style:{Style::Modern,Style::Legacy}){
            const auto old=qa/(style==Style::Modern?"preserved-local-modern":"preserved-local-legacy");
            fs::rename(ThemeFolder(local,style),old,ec);
            Check(!ec&&!PackReady(local,style)&&!SoundReady(local,style),"remove only isolated fixture via rename");
            const auto recovered=DownloadPack(local,style);
            Check(recovered.ok&&!recovered.network_acquired&&PackReady(local,style)&&!SoundReady(local,style),
                  "offline icon ZIP reinstalls during cooldown without SFX");
            Check(EnsureLocalSounds(local,style).ok&&SoundReady(local,style),"explicit offline SFX restoration");
        }
        const auto after=Secure::ReadQuota(local);
        Check(after&&after->successes==blocked.successes&&after->blocked_until==blocked.blocked_until,
              "offline restoration does not change quota");
        // Migrate old shared/grades and shared/sounds; originals remain in place.
        const auto migration=qa/"migration";
        bool prepared=true;
        for(const auto style:{Style::Modern,Style::Legacy}){
            const auto oldFolder=Secure::OldFolder(migration,style);
            fs::create_directories(oldFolder,ec);prepared &= !ec;
            fs::create_directories(migration/"sounds",ec);prepared &= !ec;
            for(const bool sound:{false,true}){
                const auto& spec=sound?fixtureSoundSpec(style):Secure::ArchiveSpec(style,false);
                const auto archive=Secure::ReadArchive(source/(sound?"SFX":"ICONS")/(!sound&&style==Style::Modern?L"Trophy_icons_2023.zip":spec.name),spec);
                const auto set=archive?Secure::Extract(*archive,style,spec):std::nullopt;
                if(!set){prepared=false;continue;}
                for(unsigned i=spec.first;i<spec.first+spec.count;++i)
                    prepared &= Write((sound?migration/"sounds":oldFolder)/Secure::Assets(style)[i].name,*(*set)[i]);
            }
        }
        Check(prepared,"legacy migration fixture");
        for(const auto style:{Style::Modern,Style::Legacy}){
            Check(MigrateLegacyPack(migration,style).ok && EnsureLocalSounds(migration,style).ok&&
                  PackReady(migration,style)&&SoundReady(migration,style),"legacy icons and WAVs safely migrated");
            Check(Secure::PinnedFolder(Secure::OldFolder(migration,style),style,0,5)&&
                  Secure::PinnedFolder(migration/"sounds",style,5,2),"original legacy assets preserved");
        }
        Check(!fs::exists(Secure::QuotaPath(migration)),"migration never charges network quota");
        const auto flat=qa/"flat-theme-migration";
        for(const auto style:{Style::Modern,Style::Legacy}) {
            const auto previous=ThemeFolder(flat,style);
            fs::create_directories(previous,ec);
            for(const auto& spec:Secure::Assets(style)) {
                const auto source=(spec.png?Folder(local,style):SoundFolder(local,style))/spec.name;
                fs::copy_file(source,previous/spec.name,ec);
                Check(!ec,"flat theme fixture");
            }
            Check(InstalledFolder(flat,style,false)==previous&&InstalledFolder(flat,style,true)==previous,
                  "previous layout remains readable");
            Check(MigrateLegacyPack(flat,style).ok&&EnsureLocalSounds(flat,style).ok&&
                  PackReady(flat,style)&&SoundReady(flat,style)&&NoStages(flat),"migrate flat theme without backup folders");
        }
        std::cout<<"local archive checks: "<<(failures==0?"PASS":"FAIL")<<"\n";
    }
    std::cout<<"failures="<<failures<<"\n";
    return failures?1:0;
}

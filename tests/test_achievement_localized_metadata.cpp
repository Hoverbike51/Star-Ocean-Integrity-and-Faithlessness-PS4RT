// SPDX-License-Identifier: GPL-2.0-or-later
#include "../launcher/achievement_localized_metadata.h"
#include <iostream>

using namespace So5Achievements;
namespace fs=std::filesystem;
static const char* type(char c){return c=='P'?"platinum":c=='G'?"gold":c=='S'?"silver":"bronze";}
static std::string fixture(std::string_view language="en-US",std::string_view source="official",
    int badGrade=-1,int duplicate=-1,int count=41,int badHidden=-1,std::string_view set="NPWR09715_00",
    bool missingDetail=false) {
    std::ostringstream o;
    o<<"{\"data\":{\"trophy_set\":{\"np_communication_id\":\""<<set<<"\"},\"display_language\":\""<<language
     <<"\",\"available_languages\":[{\"language_code\":\""<<language<<"\",\"source\":\""<<source
     <<"\"}],\"groups\":[{\"psn_group_id\":\"default\",\"trophies\":[";
    for(int i=0;i<count;++i) {
        const auto& t=LocalTrophies[i];
        if(i)o<<',';
        o<<"{\"np_communication_id\":\"NPWR09715_00\",\"psn_group_id\":\"default\",\"psn_trophy_id\":"
         <<(i==duplicate?0:i)<<",\"type\":\""<<(i==badGrade?"platinum":type(t.grade))
         <<"\",\"is_hidden\":"<<(t.hidden!=(i==badHidden)?"true":"false")
         <<",\"localized_name\":\"Example "<<i<<"\"";
        if(!missingDetail||i!=40)o<<",\"localized_detail\":\"Synthetic condition\\t"<<i<<"\"";
        o<<'}';
    }
    o<<"]}]}}";return o.str();
}
int main(int argc,char** argv){
    const fs::path directory=argc>=2?fs::path(argv[1]):fs::temp_directory_path()/("so5-meta-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    if(fs::exists(directory)||!fs::create_directories(directory)){std::cerr<<"Refusing to overwrite an existing QA folder\n";return 2;}
    const auto* en=LocalizedMetadata::Find("en"),*ja=LocalizedMetadata::Find("ja");
    if(!en||!ja||LocalizedMetadata::Find("fr")||!OfficialMetadataPath(directory,"fr").empty()||
       OfficialMetadataPath(directory,"zh-CN").filename()!="catalog-zh-hans.tsv")return 3;
    const auto body=LocalizedMetadata::Parse(fixture(),*en);
    if(!body||LocalizedMetadata::Parse(fixture("en-US","unofficial"),*en)||
       LocalizedMetadata::Parse(fixture("ja-JP"),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",1),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",-1,8),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",-1,-1,40),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",-1,-1,41,1),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",-1,-1,41,-1,"NPWR00000_00"),*en)||
       LocalizedMetadata::Parse(fixture("en-US","official",-1,-1,41,-1,"NPWR09715_00",true),*en)||
       LocalizedMetadata::Parse(std::string(40,'[')+std::string(40,']'),*en))return 4;
    const auto target=OfficialMetadataPath(directory,"en");
    if(!LocalizedMetadata::Publish(target,*body)||!ValidOfficialCatalog(target))return 5;
    const auto cat=ReadCatalog(target);
    if(!cat||!(*cat)[40]||(*cat)[40]->grade!='S'||(*cat)[40]->description!="Synthetic condition 40"||
       (*cat)[40]->icon!=directory/"NPWR09715_00"/"040.png")return 6;
    size_t calls=0;
    const auto result=ImportOfficialMetadata(directory,{"en","fr","en-US"},[&](size_t done,size_t total){
        ++calls;return done<=1&&total==1;});
    if(result.imported||result.cached!=1||result.unavailable||result.canceled||calls!=2)return 7;
    const auto canceled=ImportOfficialMetadata(directory,{"ja"},[](size_t,size_t){return false;});
    if(!canceled.canceled||fs::exists(OfficialMetadataPath(directory,"ja")))return 8;
    std::cout<<"OFFICIAL METADATA: synthetic parser/publisher/cache/locale/FR-preservation/cancel guards PASS\n";
    // Native-title classification is independent from PSRay translation provenance.
    if(!NativeTrophyLocale(L"en")||!NativeTrophyLocale(L"fr")||!NativeTrophyLocale(L"ja")||
       !NativeTrophyLocale(L"ko")||!NativeTrophyLocale(L"zh-hant")||NativeTrophyLocale(L"zh-hans")||
       NativeTrophyLocale(L"de")||NativeTrophyLocale(L"pt-br")||
       OfficialMetadataPath(directory,"en").filename()!="official-catalog-en.tsv"||
       OfficialMetadataPath(directory,"ja").filename()!="official-catalog-ja.tsv"||
       OfficialMetadataPath(directory,"zh-TW").filename()!="official-catalog-zh-hant.tsv"||
       OfficialMetadataPath(directory,"de").filename()!="catalog-de.tsv"||
       OfficialMetadataPath(directory,"pt-br").filename()!="catalog-pt-br.tsv")return 11;
    const auto shared=directory/"shared",titleDirectory=directory/"CUSA03219";
    if(!fs::create_directories(shared/"NPWR09715_00"))return 12;
    for(size_t id=0;id<41;++id) {
        auto filename="0"+std::to_string(id/10)+std::to_string(id%10)+".png";
        std::ofstream(shared/"NPWR09715_00"/filename,std::ios::binary).put('x');
    }
    const auto read=[](const fs::path& path) {
        std::ifstream input(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input),{});
    };
    const auto frOld=shared/"catalog-fr.tsv",frNew=shared/"official-catalog-fr.tsv";
    if(!WriteFallbackCatalog(frOld,true)||SelectSharedCatalog(titleDirectory,L"Français")!=frOld)return 13;
    const auto originalFrench=read(frOld);
    if(PrepareFrenchCatalog(shared)!=frNew||read(frNew)!=originalFrench||read(frOld)!=originalFrench||
       SelectSharedCatalog(titleDirectory,L"Français")!=frNew||ValidOfficialCatalog(frNew))return 14;

    const auto* de=LocalizedMetadata::Find("de"),*es=LocalizedMetadata::Find("es");
    const auto deBody=LocalizedMetadata::Parse(fixture("de-DE"),*de),
               esBody=LocalizedMetadata::Parse(fixture("es-ES"),*es);
    const auto deOld=LegacyOfficialMetadataPath(shared,"de"),deNew=OfficialMetadataPath(shared,"de");
    if(!deBody||!esBody||!LocalizedMetadata::Publish(deOld,*deBody)||
       SelectSharedCatalog(titleDirectory,L"Deutsch")!=deOld)return 15;
    const auto migrated=ImportOfficialMetadata(shared,{"de"});
    if(migrated.cached!=1||migrated.migrated!=1||migrated.imported||migrated.unavailable||
       read(deNew)!=read(deOld)||!ValidOfficialCatalog(deNew)||
       SelectSharedCatalog(titleDirectory,L"Deutsch")!=deNew)return 16;

    const auto esOld=LegacyOfficialMetadataPath(shared,"es"),esNew=OfficialMetadataPath(shared,"es");
    if(!LocalizedMetadata::Publish(esOld,*esBody))return 17;
    std::ofstream(esNew,std::ios::binary)<<"manual file must remain";
    const auto preserve=ImportOfficialMetadata(shared,{"es"});
    if(preserve.cached!=1||preserve.migrated||preserve.imported||preserve.unavailable||
       read(esNew)!="manual file must remain"||
       SelectSharedCatalog(titleDirectory,L"Español")!=esOld)return 18;

    const auto enOld=LegacyOfficialMetadataPath(shared,"en"),enNew=OfficialMetadataPath(shared,"en");
    if(!LocalizedMetadata::Publish(enOld,*body)||SelectSharedCatalog(titleDirectory,L"Italiano")!=enOld)return 19;
    const auto english=ImportOfficialMetadata(shared,{"en"});
    if(english.cached!=1||english.migrated!=1||SelectSharedCatalog(titleDirectory,L"Italiano")!=enNew)return 20;
    std::cout<<"NATIVE/ADDED NAMES: old/new read, no-network migration, exact French preservation, custom-file protection and English fallback PASS\n";
    if(argc>3&&std::string_view(argv[2])=="--legacy-dir") {
        const fs::path legacySource=argv[3], migration=directory/"actual-old-caches";
        if(!fs::create_directories(migration))return 21;
        for(const auto& l:LocalizedMetadata::Locales) {
            const auto from=LegacyOfficialMetadataPath(legacySource,l.tag),to=LegacyOfficialMetadataPath(migration,l.tag);
            if(!ValidOfficialCatalog(from)||!fs::copy_file(from,to))return 22;
        }
        const auto actual=ImportOfficialMetadata(migration);
        if(actual.cached!=std::size(LocalizedMetadata::Locales)||actual.migrated!=actual.cached||
           actual.imported||actual.unavailable||actual.canceled)return 23;
        for(const auto& l:LocalizedMetadata::Locales) {
            const auto old=LegacyOfficialMetadataPath(migration,l.tag),fresh=OfficialMetadataPath(migration,l.tag);
            if(!ValidOfficialCatalog(fresh)||read(old)!=read(fresh)||
               read(old)!=read(LegacyOfficialMetadataPath(legacySource,l.tag)))return 24;
        }
        std::cout<<"ACTUAL PREVIOUS QA: migrated "<<actual.migrated<<" locale caches byte-for-byte; no HTTP requests\n";
    }
    if(argc>2&&std::string_view(argv[2])=="--live") {
        const auto live=directory/"live";
        fs::create_directory(live);
        const auto actual=ImportOfficialMetadata(live,[&](size_t completed,size_t total){
            std::cout<<"metadata progress "<<completed<<"/"<<total<<"\n";return true;});
        std::cout<<"metadata live imported="<<actual.imported<<" cached="<<actual.cached
                 <<" unavailable="<<actual.unavailable<<" canceled="<<actual.canceled<<"\n";
        for(const auto& tag:actual.failed)std::cout<<"unavailable "<<tag<<"\n";
        size_t count=0;
        for(const auto& l:LocalizedMetadata::Locales)if(ValidOfficialCatalog(OfficialMetadataPath(live,l.tag)))++count;
        if(count!=actual.imported+actual.cached)return 9;
        std::cout<<"verified live catalogs="<<count<<" (41 entries each; no official strings stdout)\n";
        if(count!=std::size(LocalizedMetadata::Locales))return 10;
    }
    return 0;
}

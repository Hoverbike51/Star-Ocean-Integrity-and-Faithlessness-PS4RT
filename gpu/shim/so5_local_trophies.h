// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "so5_achievements.h"
#include <cstdint>
#include <vector>
#include <cstring>
#include <functional>
#include <chrono>

namespace So5Achievements {
// IDs/grades/hidden metadata checked against the public PS4 list:
// https://psray.net/trophies/4101?lang=en and https://www.psthc.fr/unjeu/star-ocean-integrity-and-faithlessness-ps4-jap/liste-trophees.htm
// Labels and conditions below are locally authored summaries, not decrypted console strings.
struct LocalTrophy { char grade; bool hidden; const char *fr, *fr_condition, *en, *en_condition; };
inline constexpr LocalTrophy LocalTrophies[] = {
    {'P',false,"Tous les trophées","Obtenir les 40 autres succès.","Complete the collection","Earn the other 40 achievements."},
    {'B',true,"Héros de Sthal","Éliminer Eitalon.","Sthal's hero","Eliminate Eitalon."},
    {'B',true,"Victoire sur Pavine","Triompher de Pavine dans les monts Eihied.","Pavine defeated","Win against Pavine in the Eihied Mountains."},
    {'B',true,"Victoire sur Der-Suul","Triompher de Der-Suul dans l'abattoir.","Der-Suul defeated","Win the Slaughtery encounter with Der-Suul."},
    {'B',true,"Victoire sur Thoras","Battre Thoras dans l'autre dimension.","Thoras defeated","Overcome Thoras in the alternate dimension."},
    {'B',true,"Victoire sur Alma","Battre le général Alma au trône.","Alma defeated","Overcome General Alma in the throne room."},
    {'S',true,"Défi céleste","Vaincre Gabriel Celeste.","Celestial challenge","Win against Gabriel Celeste."},
    {'G',true,"Défi divin","Vaincre la Reine éthérée.","Divine challenge","Win against the Ethereal Queen."},
    {'S',true,"Fin de Miki","Découvrir l'épilogue de Miki.","Miki's epilogue","Experience Miki's final scene."},
    {'S',true,"Fin de Victor","Découvrir l'épilogue de Victor.","Victor's epilogue","Experience Victor's final scene."},
    {'S',true,"Fin de Fiore","Découvrir l'épilogue de Fiore.","Fiore's epilogue","Experience Fiore's final scene."},
    {'S',true,"Fin d'Emmerson","Découvrir l'épilogue d'Emmerson.","Emmerson's epilogue","Experience Emmerson's final scene."},
    {'S',true,"Fin d'Anne","Découvrir l'épilogue d'Anne.","Anne's epilogue","Experience Anne's final scene."},
    {'S',true,"Fin de Rélia","Découvrir l'épilogue de Rélia.","Relia's epilogue","Experience Relia's final scene."},
    {'B',true,"Nouvelle aventure","Lancer une deuxième partie.","Another adventure","Begin a new playthrough after the first."},
    {'B',false,"Renfort","Déclencher une réserve de vitesse.","Reinforcement","Trigger a reserve rush."},
    {'B',false,"Contre-attaque","Réussir une riposte.","Counterattack","Perform a successful riposte."},
    {'B',true,"Retraite tactique","S'échapper d'un combat.","Tactical retreat","Escape a battle."},
    {'B',false,"Réaction pendant une scène","Déclencher une émote pendant une cinématique.","Cutscene reaction","Perform an emote in a cutscene."},
    {'S',true,"Niveau ultime","Atteindre le niveau 255.","Ultimate level","Reach level 255."},
    {'S',false,"Difficulté Univers","Finir l'aventure en mode Univers.","Universe challenge","Finish the story on Universe."},
    {'G',true,"Difficulté Chaos","Finir l'aventure en mode Chaos.","Chaos challenge","Finish the story on Chaos."},
    {'B',false,"Première création","Fabriquer un premier objet.","First creation","Craft your first item."},
    {'S',true,"Toutes les recettes","Déverrouiller la totalité des recettes de création.","Recipe collection","Unlock every crafting recipe."},
    {'B',true,"Médecine suprême","Fabriquer le meilleur objet médicinal.","Master medicine","Craft the highest-value medicine."},
    {'B',true,"Cuisine suprême","Fabriquer le meilleur aliment.","Master cooking","Craft the highest-value food."},
    {'B',true,"Métal suprême","Fabriquer le métal de plus grande valeur.","Master metallurgy","Craft the highest-value metal."},
    {'B',true,"Nature suprême","Fabriquer l'objet naturel de plus grande valeur.","Master nature","Craft the highest-value natural item."},
    {'B',true,"Magie suprême","Fabriquer l'objet magique de plus grande valeur.","Master sorcery","Craft the highest-value magical item."},
    {'B',true,"Mécanique suprême","Fabriquer l'objet mécanique de plus grande valeur.","Master engineering","Craft the highest-value mechanical item."},
    {'S',true,"Erreur de synthèse","Produire un objet indésirable.","Synthesis mishap","Produce an unwanted item."},
    {'B',false,"Arsenal complet","Acquérir chaque technique de combat et sort glypturgique.","Complete arsenal","Acquire every combat skill and signeturgical spell."},
    {'S',false,"Maîtrise des rôles","Acquérir la grande majorité des rôles.","Role mastery","Collect most available roles."},
    {'B',false,"Vétéran","Acquérir 50 % des trophées de combat.","Battle veteran","Collect 50% of battle trophies."},
    {'S',false,"Maîtrise du combat","Acquérir 100 % des trophées de combat.","Battle mastery","Collect 100% of battle trophies."},
    {'B',false,"Demi-bestiaire","Rencontrer 50 % des ennemis.","Half bestiary","Encounter 50% of enemies."},
    {'S',false,"Bestiaire complet","Rencontrer 100 % des ennemis.","Complete bestiary","Encounter 100% of enemies."},
    {'B',false,"Demi-collection","Enregistrer 50 % des objets.","Half collection","Record 50% of items."},
    {'S',false,"Collection complète","Enregistrer 100 % des objets.","Complete item catalogue","Record 100% of items."},
    {'B',false,"Demi-quêtes","Terminer 50 % des quêtes.","Half the quests","Finish 50% of quests."},
    {'S',false,"Toutes les quêtes","Terminer 100 % des quêtes.","Quest completion","Finish 100% of quests."},
};
static_assert(std::size(LocalTrophies)==41);
struct PngSpan { size_t offset{}, size{}; };
using PngTable=std::array<PngSpan,41>;
inline uint64_t Be(const std::vector<unsigned char>& b,size_t at,size_t n) {
    uint64_t value=0; for(size_t i=0;i<n;++i) value=(value<<8)|b[at+i]; return value;
}
// Only unencrypted PNG directory entries are consumed; ESFM payloads are not interpreted.
inline std::optional<PngTable> TrpPngs(const std::vector<unsigned char>& bytes) {
    if(bytes.size()<96 || Be(bytes,0,4)!=0xdca24d00 || Be(bytes,4,4)!=3 ||
       Be(bytes,8,8)!=bytes.size() || Be(bytes,20,4)!=64) return std::nullopt;
    const auto count=Be(bytes,16,4);
    if(count>512 || count>(bytes.size()-96)/64) return std::nullopt;
    PngTable table{};
    const unsigned char signature[]={137,80,78,71,13,10,26,10};
    for(size_t i=0;i<count;++i) {
        const size_t p=96+64*i;
        const auto* name=reinterpret_cast<const char*>(bytes.data()+p);
        if(std::memcmp(name,"TROP",4)!=0 || std::memcmp(name+7,".PNG",4)!=0 || name[11]!=0) continue;
        const int id=Number(std::string_view(name+4,3));
        if(id<0 || id>=int(table.size()) || table[id].size || Be(bytes,p+48,4)!=0) return std::nullopt;
        const auto offset=Be(bytes,p+32,8),length=Be(bytes,p+40,8);
        if(offset<96+count*64 || offset>bytes.size() || length>bytes.size()-offset ||
           length<33 || length>1024*1024 || std::memcmp(bytes.data()+offset,signature,8)!=0 ||
           std::memcmp(bytes.data()+offset+12,"IHDR",4)!=0) return std::nullopt;
        const auto w=Be(bytes,size_t(offset)+16,4),h=Be(bytes,size_t(offset)+20,4);
        if(!w || w>512 || !h || h>512) return std::nullopt;
        table[id]={size_t(offset),size_t(length)};
    }
    for(size_t i=0;i<table.size();++i) {
        if(!table[i].size) return std::nullopt;
        for(size_t j=0;j<i;++j)
            if(table[i].offset<table[j].offset+table[j].size && table[j].offset<table[i].offset+table[i].size)
                return std::nullopt;
    }
    return table;
}
inline std::filesystem::path SharedDirectory(const std::filesystem::path& directory) {
    return directory.empty()?std::filesystem::path{}:directory.parent_path()/L"shared";
}
inline bool SupportedTrophyTitle(std::wstring_view id) {
    return id==L"CUSA03219" || id==L"CUSA03246" || id==L"CUSA01722" || id==L"CUSA03567";
}
inline std::filesystem::path GeneratedCatalogPath(const std::filesystem::path& directory,bool french) {
    return SharedDirectory(directory)/(french?L"official-catalog-fr.tsv":L"catalog-en.tsv");
}
inline bool SharedCatalogValid(const std::filesystem::path& path) {
    auto entries=ReadCatalog(path);
    if(!entries) return false;
    const auto folder=path.parent_path()/"NPWR09715_00";
    for(size_t id=0;id<entries->size();++id) {
        const auto& entry=(*entries)[id];
        if(id>=41) { if(entry) return false; continue; }
        if(!entry || entry->grade!=LocalTrophies[id].grade || entry->hidden!=LocalTrophies[id].hidden ||
           entry->icon.parent_path()!=folder) return false;
        std::error_code ec;
        if(!std::filesystem::is_regular_file(entry->icon,ec) || ec) return false;
    }
    return true;
}
inline std::wstring TrophyLocale(std::wstring_view label) {
    if(label==L"Français")return L"fr";
    if(label==L"Español")return L"es";
    if(label==L"Português")return L"pt";
    if(label==L"Português (Brasil)")return L"pt-br";
    if(label==L"Italiano")return L"it";
    if(label==L"Deutsch")return L"de";
    if(label==L"Русский")return L"ru";
    if(label==L"简体中文")return L"zh-hans";
    if(label==L"繁體中文")return L"zh-hant";
    if(label==L"한국어")return L"ko";
    if(label==L"日本語")return L"ja";
    return L"en";
}
// File naming follows original SO5 game-text support, not PSN's wider
// trophy-language list. English/French (CUSA03219/CUSA03246), Japanese
// (CUSA01722), Korean and Traditional Chinese (CUSA03567) are verified title
// locales. The Simplified Chinese storefront is not evidence that the game
// itself contains that script. Added trophy translations keep catalog-* names.
inline bool NativeTrophyLocale(std::wstring_view tag) {
    return tag==L"en" || tag==L"fr" || tag==L"ja" || tag==L"ko" || tag==L"zh-hant";
}
inline std::filesystem::path PreferredSharedCatalogPath(const std::filesystem::path& shared,std::wstring_view tag) {
    if(shared.empty())return {};
    return shared/((NativeTrophyLocale(tag)?L"official-catalog-":L"catalog-")+std::wstring(tag)+L".tsv");
}
inline std::filesystem::path LegacySharedCatalogPath(const std::filesystem::path& shared,std::wstring_view tag) {
    if(shared.empty())return {};
    return shared/(L"official-"+std::wstring(tag)+L".tsv");
}
inline bool LocalMetadataValid(const std::filesystem::path& path);
inline std::filesystem::path SelectSharedCatalog(const std::filesystem::path& directory,std::wstring_view language,
    bool require_artwork=true) {
    const auto shared=SharedDirectory(directory);
    if(shared.empty())return {};
    const auto valid=[&](const std::filesystem::path& path) {
        return require_artwork?SharedCatalogValid(path):LocalMetadataValid(path);
    };
    const auto locale=TrophyLocale(language);
    const auto preferred=PreferredSharedCatalogPath(shared,locale);
    if(valid(preferred))return preferred;
    // The existing French translation remains readable before migration.
    if(locale==L"fr") {
        const auto fr=shared/L"catalog-fr.tsv";
        if(valid(fr))return fr;
    }
    const auto legacy=LegacySharedCatalogPath(shared,locale);
    if(valid(legacy))return legacy;
    // No matching complete locale: prefer verified English over local summary.
    if(locale!=L"en") {
        const auto en=PreferredSharedCatalogPath(shared,L"en");
        if(valid(en))return en;
        const auto old=LegacySharedCatalogPath(shared,L"en");
        if(valid(old))return old;
    }
    const auto en=shared/L"catalog-en.tsv";
    if(valid(en))return en;
    return {};
}
inline bool WriteFallbackCatalog(const std::filesystem::path& path,bool french) {
    // Preserve an existing compatible translation; only produce missing fallback tables.
    if(auto existing=ReadCatalog(path); existing) {
        bool valid=true;
        for(size_t id=0;id<41;++id)
            valid &= (*existing)[id] && (*existing)[id]->grade==LocalTrophies[id].grade &&
                      (*existing)[id]->hidden==LocalTrophies[id].hidden;
        if(valid) return true;
    }
    std::error_code ec;
    // Do not overwrite a manually placed, incompatible file without review.
    if(std::filesystem::exists(path,ec)||ec) return false;
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out<<"PS4RT-TROPHIES\t1\nS\t0\tNPWR09715_00\tStar Ocean 5\tLocal TRP artwork; summarized conditions\n";
    for(size_t id=0;id<std::size(LocalTrophies);++id) {
        const auto& t=LocalTrophies[id];
        out<<"T\t0\t"<<id<<'\t'<<t.grade<<"\t-1\t0\t"<<int(t.hidden)<<'\t'
           <<(french?t.fr:t.en)<<'\t'<<(french?t.fr_condition:t.en_condition)<<'\n';
    }
    out.close();
    return bool(out) && ReadCatalog(path).has_value();
}
inline bool LocalMetadataValid(const std::filesystem::path& path) {
    const auto entries=ReadCatalog(path);
    if(!entries)return false;
    const auto folder=path.parent_path()/"NPWR09715_00";
    for(size_t id=0;id<entries->size();++id) {
        const auto& entry=(*entries)[id];
        if(id>=41){if(entry)return false;continue;}
        if(!entry||entry->grade!=LocalTrophies[id].grade||
           entry->hidden!=LocalTrophies[id].hidden||entry->icon.parent_path()!=folder)return false;
    }
    return true;
}
// Preserve the previous French translation byte-for-byte; the filename denotes
// a native title locale, not a claim that authored text was decrypted from TRP.
// The old name remains a fallback and is never deleted/overwritten.
inline std::filesystem::path PrepareFrenchCatalog(const std::filesystem::path& shared) {
    namespace fs=std::filesystem;
    const auto preferred=PreferredSharedCatalogPath(shared,L"fr");
    if(LocalMetadataValid(preferred))return preferred;
    const auto previous=shared/L"catalog-fr.tsv";
    std::error_code ec;
    if(LocalMetadataValid(previous)) {
        const auto status=fs::symlink_status(previous,ec);
        if(!ec&&fs::is_regular_file(status)&&!fs::exists(preferred,ec)&&!ec) {
            // copy_options::none prevents replacement even if another writer
            // creates the preferred name while this migration is running.
            fs::copy_file(previous,preferred,fs::copy_options::none,ec);
            if(!ec&&LocalMetadataValid(preferred))return preferred;
        }
        return previous;
    }
    if(WriteFallbackCatalog(preferred,true))return preferred;
    return {};
}
inline std::optional<std::vector<unsigned char>> ReadTrp(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size=std::filesystem::file_size(path,ec);
    if(ec || size<96 || size>16*1024*1024) return std::nullopt;
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size)) || !TrpPngs(bytes)) return std::nullopt;
    return bytes;
}
inline bool SameGameTrp(const std::filesystem::path& selected,const std::filesystem::path& installed) {
    // The title metadata is encrypted in some archives. Accept the selected pack only
    // if identical to the validated local game's own TRP, not merely a 41-entry archive.
    auto a=ReadTrp(selected), b=ReadTrp(installed);
    return a && b && *a==*b;
}
inline bool PrepareSharedCatalog(const std::filesystem::path& directory,const std::filesystem::path& trp,
    std::wstring_view title,const std::function<bool(unsigned,unsigned)>& progress={}) {
    namespace fs=std::filesystem;
    if(directory.empty() || !SupportedTrophyTitle(title))return false;
    auto bytes=ReadTrp(trp);
    if(!bytes)return false;
    const auto table=TrpPngs(*bytes);
    if(!table)return false;
    const auto shared=SharedDirectory(directory), folder=shared/"NPWR09715_00";
    std::error_code ec;
    fs::create_directories(shared,ec);if(ec)return false;
    const auto french=PrepareFrenchCatalog(shared);
    if(french.empty() ||
       !WriteFallbackCatalog(shared/L"catalog-en.tsv",false))return false;
    // Selecting the same valid TRP again reuses the one shared illustration set.
    if(SharedCatalogValid(french) && SharedCatalogValid(shared/L"catalog-en.tsv")) {
        bool identical=true;
        for(size_t id=0;id<table->size() && identical;++id) {
            std::string file="000.png";file[1]=char('0'+id/10);file[2]=char('0'+id%10);
            const auto span=(*table)[id];
            std::error_code e;const auto size=fs::file_size(folder/file,e);
            if(e || size!=span.size){identical=false;break;}
            std::vector<unsigned char> existing(span.size);
            std::ifstream in(folder/file,std::ios::binary);
            identical=bool(in.read(reinterpret_cast<char*>(existing.data()),std::streamsize(existing.size()))) &&
                      std::memcmp(existing.data(),bytes->data()+span.offset,span.size)==0;
        }
        if(identical)return !progress || progress(41,41);
    }
    const auto suffix=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto stage=shared/(".trp-stage-"+suffix), backup=shared/(".trp-previous-"+suffix);
    if(!fs::create_directory(stage,ec)||ec)return false;
    // All files in the newly-created stage have fixed names. No recursive deletion.
    const auto discard=[&] {
        std::error_code ignored;
        for(size_t id=0;id<41;++id) {
            std::string file="000.png";file[1]=char('0'+id/10);file[2]=char('0'+id%10);
            fs::remove(stage/file,ignored);
        }
        fs::remove(stage,ignored);
    };
    if(progress && !progress(0,41)){discard();return false;}
    for(size_t id=0;id<table->size();++id) {
        std::string file="000.png"; file[1]=char('0'+id/10); file[2]=char('0'+id%10);
        const auto region=(*table)[id];
        std::ofstream out(stage/file,std::ios::binary|std::ios::trunc);
        if(!out.write(reinterpret_cast<const char*>(bytes->data()+region.offset),std::streamsize(region.size))) {
            out.close();discard();return false;
        }
        out.close();if(!out){discard();return false;}
        if(progress && !progress(unsigned(id+1),41)){discard();return false;}
    }
    bool had_previous=fs::exists(folder,ec);
    if(ec){discard();return false;}
    if(had_previous){fs::rename(folder,backup,ec);if(ec){discard();return false;}}
    fs::rename(stage,folder,ec);
    if(ec) {
        if(had_previous){std::error_code rollback;fs::rename(backup,folder,rollback);}
        discard();return false;
    }
    return SharedCatalogValid(french) && SharedCatalogValid(shared/L"catalog-en.tsv");
}
// Resolve is read-only. Illustration extraction is only initiated by the explicit
// PrepareSharedCatalog action after the user selects a matching local TRP.
inline std::filesystem::path ResolveLocalCatalog(const std::filesystem::path& directory,
    std::wstring_view title,std::wstring_view language) {
    if(directory.empty()) return {};
    if(SupportedTrophyTitle(title)) {
        auto prepared=SelectSharedCatalog(directory,language);
        if(!prepared.empty())return prepared;
    }
    const auto manual=directory/CatalogName;
    if(ReadCatalog(manual)) return manual;
    // Existing metadata can still be displayed with placeholders if artwork
    // is absent or incomplete. Never regenerate that artwork during resolution.
    if(SupportedTrophyTitle(title)) {
        auto metadata=SelectSharedCatalog(directory,language,false);
        if(!metadata.empty())return metadata;
    }
    return manual;
}
// Compatibility with older callers: the legacy source parameter is ignored;
// it cannot grant permission to extract any artwork.
inline std::filesystem::path ResolveLocalCatalog(const std::filesystem::path& directory,
    const std::filesystem::path&,std::wstring_view title,std::wstring_view language) {
    return ResolveLocalCatalog(directory,title,language);
}
inline std::filesystem::path ResolveLocalCatalog(const std::filesystem::path& directory,
    const std::filesystem::path&,std::wstring_view title,bool french) {
    return ResolveLocalCatalog(directory,title,std::wstring_view(french?L"Français":L"English"));
}
}

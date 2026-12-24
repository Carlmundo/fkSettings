#pragma once
#include <cstddef>
#include <string>
#include "Language.h"

namespace SecretWeapons
{
    struct WeaponStrings
    {
        std::wstring strSalvationArmy;
        std::wstring strMBBomb;
        std::wstring strSheepStrike;
        std::wstring strCarpetBomb;
        std::wstring strClonedSheep;
        std::wstring strConcreteDonkey;
        std::wstring strNuclearBomb;
        std::wstring strMagicBullet;
        std::wstring strMineStrike;
        std::wstring strWormStrike;
        std::wstring strNoBounces;
        std::wstring strReinforcements;
        std::wstring hintReinforcements;
    };

    // Imported menu names; longer native alternatives are kept as commented assignments.
    inline WeaponStrings MakeWeaponStrings(const std::string& language)
    {
        WeaponStrings strings{};
        switch (Language::Index(language))
        {
        case 0: // cs
            strings.strSalvationArmy = L"Armáda spásy";
            strings.strMBBomb = L"MB bomba";
            strings.strSheepStrike = L"Ovčí útok";
            strings.strCarpetBomb = L"Kobercová bomba";
            strings.strClonedSheep = L"Naklon. ovce";
            strings.strConcreteDonkey = L"Betonový osel";
            strings.strNuclearBomb = L"Jaderná bomba";
            strings.strMagicBullet = L"Magická kulka";
            strings.strMineStrike = L"Minový nálet";
            strings.strWormStrike = L"Červí nálet";
            strings.strNoBounces = L"Počet odrazů";
            strings.strReinforcements = L"Posily";
            strings.hintReinforcements = L"\nPomocí této volby přidáš do svého týmu nové červy.";
            break;

        case 1: // de
            strings.strSalvationArmy = L"Heilsarmee";
            strings.strMBBomb = L"MB-Bombe";
            strings.strSheepStrike = L"Schafsangriff";
            strings.strCarpetBomb = L"Bombenteppich";
            strings.strClonedSheep = L"Schafsklon";
            strings.strConcreteDonkey = L"Betonesel";
            strings.strNuclearBomb = L"Atombombe";
            strings.strMagicBullet = L"Zauberkugel";
            strings.strMineStrike = L"Minenangriff";
            strings.strWormStrike = L"Würmerangriff";
            strings.strNoBounces = L"Anzahl Abpraller";
            strings.strReinforcements = L"Verstärkung";
            strings.hintReinforcements = L"\nDamit kannst du neue Würmer für dein Team absetzen.";
            break;

        case 2: // en
        default: // Unknown or missing language uses English.
            strings.strSalvationArmy = L"Salvation Army";
            strings.strMBBomb = L"MB Bomb";
            strings.strSheepStrike = L"Sheep Strike";
            strings.strCarpetBomb = L"Carpet Bomb";
            strings.strClonedSheep = L"Cloned Sheep";
            strings.strConcreteDonkey = L"Concrete Donkey";
            strings.strNuclearBomb = L"Nuclear Bomb";
            strings.strMagicBullet = L"Magic Bullet";
            strings.strMineStrike = L"Mine Strike";
            strings.strWormStrike = L"Worm Strike";
            strings.strNoBounces = L"No. bounces";
            strings.strReinforcements = L"Reinforcements";
            strings.hintReinforcements = L"\nUse this to deploy new worms to your team.";
            break;

        case 3: // es
            strings.strSalvationArmy = L"Ejército de Salvación";
            strings.strMBBomb = L"Bomba MB";
            strings.strSheepStrike = L"Ataque Ovejas";
            strings.strCarpetBomb = L"Bomba Carpet";
            strings.strClonedSheep = L"Oveja Clónica";
            strings.strConcreteDonkey = L"Burro de Hormigón";
            strings.strNuclearBomb = L"Bomba Nuclear";
            strings.strMagicBullet = L"Bala Mágica";
            strings.strMineStrike = L"Lluvia de minas";
            strings.strWormStrike = L"Ataque Worm";
            strings.strNoBounces = L"Número de rebotes";
            strings.strReinforcements = L"Refuerzos";
            strings.hintReinforcements = L"\nUsa esta opción para desplegar nuevos gusanos en tu equipo.";
            break;

        case 4: // es-419
            strings.strSalvationArmy = L"Ejército Salva";
            strings.strMBBomb = L"Bomba MB";
            strings.strSheepStrike = L"Ataque ovejuno";
            strings.strCarpetBomb = L"Bomba arrasa";
            strings.strClonedSheep = L"Oveja clónica";
            strings.strConcreteDonkey = L"Burro de hormigón";
            strings.strNuclearBomb = L"Bomba nuclear";
            strings.strMagicBullet = L"Bala mágica";
            strings.strMineStrike = L"Lluvia de minas";
            strings.strWormStrike = L"Ataque de gusanos";
            strings.strNoBounces = L"Número de rebotes";
            strings.strReinforcements = L"Refuerzos";
            strings.hintReinforcements = L"\nUsa esta opción para desplegar nuevos gusanos en tu equipo.";
            break;

        case 5: // fr
            strings.strSalvationArmy = L"Armée du salut";
            strings.strMBBomb = L"Bombe MB";
            strings.strSheepStrike = L"Attaque du mouton";
            strings.strCarpetBomb = L"Bombe tapis";
            strings.strClonedSheep = L"Mouton cloné";
            strings.strConcreteDonkey = L"Âne de ciment";
            strings.strNuclearBomb = L"Bombe nucléaire";
            strings.strMagicBullet = L"Balle magique";
            strings.strMineStrike = L"Attaque à la mine";
            strings.strWormStrike = L"Attaque de vers";
            strings.strNoBounces = L"Nombre de rebonds";
            strings.strReinforcements = L"Renforts";
            strings.hintReinforcements = L"\nUtilisez cette option pour déployer de nouveaux vers dans votre équipe.";
            break;

        case 6: // is
            strings.strSalvationArmy = L"Hjálpræðisherinn";
            strings.strMBBomb = L"MB-sprengja";
            strings.strSheepStrike = L"Kindarárás";
            strings.strCarpetBomb = L"Teppasprengja";
            strings.strClonedSheep = L"Klónuð kind";
            strings.strConcreteDonkey = L"Steypuasninn";
            strings.strNuclearBomb = L"Kjarnorkusprengja";
            strings.strMagicBullet = L"Töfrakúla";
            strings.strMineStrike = L"Jarðsprengjuárás";
            strings.strWormStrike = L"Ormaárás";
            strings.strNoBounces = L"Fjöldi skoppa";
            strings.strReinforcements = L"Liðsauki";
            strings.hintReinforcements = L"\nNotaðu þetta til að bæta nýjum ormum við liðið þitt.";
            break;

        case 7: // it
            strings.strSalvationArmy = L"Esercito della salvezza";
            strings.strMBBomb = L"Bomba MB";
            strings.strSheepStrike = L"Attacco Pecore";
            strings.strCarpetBomb = L"Bomba tappeto";
            strings.strClonedSheep = L"Pecora clonata";
            strings.strConcreteDonkey = L"Asino cemento";
            strings.strNuclearBomb = L"Bomba nucleare";
            strings.strMagicBullet = L"Pallottola magica";
            strings.strMineStrike = L"Attacco mine";
            strings.strWormStrike = L"Attacco dei vermi";
            strings.strNoBounces = L"Numero di rimbalzi";
            strings.strReinforcements = L"Rinforzi";
            strings.hintReinforcements = L"\nUsa questa opzione per schierare nuovi vermi nella tua squadra.";
            break;

        case 8: // nl
            strings.strSalvationArmy = L"Leger des Twijfels";
            strings.strMBBomb = L"MB Bom";
            strings.strSheepStrike = L"Schaapaanval";
            strings.strCarpetBomb = L"Tapijt Bom";
            strings.strClonedSheep = L"Namaakschapen";
            strings.strConcreteDonkey = L"Betonnen Ezel";
            strings.strNuclearBomb = L"Atoombom";
            strings.strMagicBullet = L"Tover Kogel";
            strings.strMineStrike = L"Mijnenregen";
            strings.strWormStrike = L"Wormenaanval";
            strings.strNoBounces = L"Aantal stuiters";
            strings.strReinforcements = L"Versterkingen";
            strings.hintReinforcements = L"\nGebruik deze optie om nieuwe wormen aan je team toe te voegen.";
            break;

        case 9: // pl
            strings.strSalvationArmy = L"Armia Zbawienia";
            strings.strMBBomb = L"Bomba megabajtowa";
            strings.strSheepStrike = L"Owczy atak";
            strings.strCarpetBomb = L"Nalot dywanowy";
            strings.strClonedSheep = L"Sklonowane owce";
            strings.strConcreteDonkey = L"Betonowy osioł";
            strings.strNuclearBomb = L"Bomba nuklearna";
            strings.strMagicBullet = L"Magiczny pocisk";
            strings.strMineStrike = L"Atak Minowy";
            strings.strWormStrike = L"Robaczy Atak";
            strings.strNoBounces = L"Liczba odbić";
            strings.strReinforcements = L"Posiłki";
            strings.hintReinforcements = L"\nUżyj tej opcji, aby zrzucić nowe robaki dla swojej drużyny.";
            break;

        case 10: // pt
            strings.strSalvationArmy = L"Exército de Resgate";
            strings.strMBBomb = L"Bomba MB";
            strings.strSheepStrike = L"Ataque Ovelhas";
            strings.strCarpetBomb = L"Bomba Carpete";
            strings.strClonedSheep = L"Ovelha Clonada";
            strings.strConcreteDonkey = L"Burro de Cimento";
            strings.strNuclearBomb = L"Bomba Nuclear";
            strings.strMagicBullet = L"Bala Mágica";
            strings.strMineStrike = L"Ataque de Minas";
            strings.strWormStrike = L"Ataque Minhoca";
            strings.strNoBounces = L"Número de ressaltos";
            strings.strReinforcements = L"Reforços";
            strings.hintReinforcements = L"\nUsa esta opção para lançar novas minhocas para a tua equipa.";
            break;

        case 11: // pt-br
            strings.strSalvationArmy = L"Exército da Salvação";
            strings.strMBBomb = L"Bomba MB";
            strings.strSheepStrike = L"Golpe de Áries";
            strings.strCarpetBomb = L"Tapete Voador";
            strings.strClonedSheep = L"Carneiro-Bomba 2";
            strings.strConcreteDonkey = L"Asno Duro";
            strings.strNuclearBomb = L"Bomba Nuclear";
            strings.strMagicBullet = L"Bala Mágica";
            strings.strMineStrike = L"Ataque de Minas";
            strings.strWormStrike = L"Ataque de Minhocas";
            strings.strNoBounces = L"Número de quiques";
            strings.strReinforcements = L"Reforços";
            strings.hintReinforcements = L"\nUse esta opção para lançar novas minhocas para a sua equipe.";
            break;

        case 12: // ru
            strings.strSalvationArmy = L"Армия спасения";
            strings.strMBBomb = L"Бомба МБ";
            strings.strSheepStrike = L"Удар овец";
            strings.strCarpetBomb = L"Ковровая бомбардировка";
            strings.strClonedSheep = L"Клонированная овца";
            strings.strConcreteDonkey = L"Бетонный осёл";
            strings.strNuclearBomb = L"Атомная бомба";
            strings.strMagicBullet = L"Волшебная пуля";
            strings.strMineStrike = L"Минный удар";
            strings.strWormStrike = L"Удар червей";
            strings.strNoBounces = L"Число отскоков";
            strings.strReinforcements = L"Подкрепление";
            strings.hintReinforcements = L"\nИспользуйте эту опцию, чтобы высадить новых червяков для своей команды.";
            break;

        case 13: // sv
            strings.strSalvationArmy = L"Frälsningsarmén";
            strings.strMBBomb = L"MB Bomb";
            strings.strSheepStrike = L"Får-attack";
            strings.strCarpetBomb = L"Bomb Matta";
            strings.strClonedSheep = L"Klonat Får";
            strings.strConcreteDonkey = L"Betong Åsna";
            strings.strNuclearBomb = L"Atom Bomb";
            strings.strMagicBullet = L"Magisk Kula";
            strings.strMineStrike = L"Minangrepp";
            strings.strWormStrike = L"Maskangrepp";
            strings.strNoBounces = L"Antal studsar";
            strings.strReinforcements = L"Förstärkning";
            strings.hintReinforcements = L"\nAnvänd det här alternativet för att släppa ner nya maskar till ditt lag.";
            break;
        case 14: // zh-Hans
            strings.strSalvationArmy = L"救世军";
            strings.strMBBomb = L"MB炸弹";
            strings.strSheepStrike = L"绵羊空袭";
            strings.strCarpetBomb = L"地毯式轰炸";
            strings.strClonedSheep = L"克隆绵羊";
            strings.strConcreteDonkey = L"混凝土大笨驴";
            strings.strNuclearBomb = L"核弹";
            strings.strMagicBullet = L"魔术子弹";
            strings.strMineStrike = L"地雷空袭";
            strings.strWormStrike = L"虫虫空袭";
            strings.strNoBounces = L"弹跳次数";
            strings.strReinforcements = L"增援";
            strings.hintReinforcements = L"\n启用此选项，让空投的虫虫加入你的队伍。";
            break;

        }
        return strings;
    }
}

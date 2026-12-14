#include "Language.h"
#include <fstream>
#include <iterator>

namespace Language
{
    std::string Read()
    {
        std::ifstream file("language.txt", std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    ButtonLabel AdvancedOptions(const std::string& language)
    {
        switch (Index(language))
        {
        case 0: return { L"Pokročilá nastavení" };
        case 1: return { L"Erweiterte Einstellungen" };
        case 3: case 4: return { L"Opciones avanzadas" };
        case 5: return { L"Options avancées" };
        case 6: return { L"Aukastillingar" };
        case 7: return { L"Impostazioni avanzate" };
        case 8: return { L"Uitgebreide instellingen" };
        case 9: return { L"Zaawansowane opcje" };
        case 10: case 11: return { L"Opções Avançadas" };
        case 12: return { L"Расширенные настройки", true };
        case 13: return { L"Avancerade inställningar" };
        case 14: return { L"高级选项" };
        default: return { L"Advanced options" };
        }
    }
}

#pragma once
#include <cstddef>
#include <string>

namespace Language
{
    // Keep this ordering in sync with the translation tables and button labels.
    inline size_t Index(std::string code)
    {
        static const char* const languages[] = {
            "cs", "de", "en", "es", "es-419", "fr", "is", "it", "nl", "pl", "pt", "pt-br", "ru", "sv", "zh-Hans"
        };
        if (code.compare(0, 3, "\xEF\xBB\xBF") == 0) code.erase(0, 3);
        const auto first = code.find_first_not_of(" \t\r\n");
        if (first != std::string::npos)
        {
            code = code.substr(first, code.find_last_not_of(" \t\r\n") - first + 1);
            for (size_t i = 0; i < sizeof(languages) / sizeof(languages[0]); ++i)
                if (code == languages[i]) return i;
        }
        return 2; // English fallback.
    }

    struct ButtonLabel
    {
        const wchar_t* text;
        bool leftAlign = false;
    };

    ButtonLabel AdvancedOptions(const std::string& language);
    std::string Read();
}

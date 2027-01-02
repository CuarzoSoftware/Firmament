#include <Core/Types.h>

std::string ShortText(const std::string &text, size_t maxChars) noexcept
{
    size_t chars { 0 };

    for (size_t i = 0; i < text.size(); i++)
        if ((text[i] & 0xC0) != 0x80 && chars++ == maxChars)
            return text.substr(0, i) + "…";

    return text;
}

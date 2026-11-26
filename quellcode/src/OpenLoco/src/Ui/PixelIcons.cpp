#include "PixelIcons.h"
#include "Graphics/DrawingContext.h"

namespace OpenLoco::Ui::PixelIcons
{
    PaletteIndex_t colour(char c)
    {
        switch (c)
        {
            case 'K': return PaletteIndex::black0;
            case 'R': return Colours::getShade(Colour::mutedDarkRed, 7);
            case 'E': return Colours::getShade(Colour::mutedYellow, 9);
            case 'D': return Colours::getShade(Colour::brown, 5);
            case 'M': return Colours::getShade(Colour::grey, 9);
            case 'm': return Colours::getShade(Colour::grey, 5);
            case 't': return Colours::getShade(Colour::brown, 4);
            case 'V': return Colours::getShade(Colour::grey, 2);
            case 'O': return Colours::getShade(Colour::orange, 7);
            case 'o': return Colours::getShade(Colour::orange, 5);
            case 'C': return Colours::getShade(Colour::brown, 8);
            case 'c': return Colours::getShade(Colour::brown, 5);
            case 'U': return Colours::getShade(Colour::mutedDarkTeal, 7);
            case 'g': return Colours::getShade(Colour::green, 5);
            case 'G': return Colours::getShade(Colour::darkGreen, 1);
            case 'Y': return Colours::getShade(Colour::yellow, 7);
            case 'P': return Colours::getShade(Colour::grey, 7);
            case 'p': return Colours::getShade(Colour::grey, 4);
            case 'B': return Colours::getShade(Colour::green, 7);
            case 'b': return Colours::getShade(Colour::green, 4);
            case 'W': return Colours::getShade(Colour::blue, 7);
            case 'w': return Colours::getShade(Colour::black, 4);
            case 'L': return Colours::getShade(Colour::yellow, 9);
            case 'S': return Colours::getShade(Colour::grey, 6);
            case 's': return Colours::getShade(Colour::grey, 3);
            // Added for the network menu icons.
            case 'H': return Colours::getShade(Colour::white, 9);
            case 'Z': return Colours::getShade(Colour::mutedOrange, 9);
            case 'r': return Colours::getShade(Colour::red, 7);
            default: return PaletteIndex::transparent;
        }
    }

    // Greyed out, but still readable: every letter keeps roughly its brightness in grey, and the
    // outline stays dark. The first version used two flat greys, which on the translucent
    // network menu melted into the background (photo from the players, 24.11.2026).
    static PaletteIndex_t greyed(char c)
    {
        switch (c)
        {
            case 'K': return Colours::getShade(Colour::grey, 0);
            case 'H':
            case 'M':
            case 'E':
            case 'L':
            case 'Z':
            case 'S':
            case 'P': return Colours::getShade(Colour::grey, 9);
            case 'b':
            case 'c':
            case 'p':
            case 's':
            case 't':
            case 'o':
            case 'w':
            case 'g':
            case 'D':
            case 'V': return Colours::getShade(Colour::grey, 4);
            default: return Colours::getShade(Colour::grey, 7);
        }
    }

    void draw(Gfx::DrawingContext& drawingCtx, std::span<const char* const> rows, int32_t left, int32_t top, bool greyed)
    {
        int32_t y = top;
        for (const char* row : rows)
        {
            int32_t x = left;
            for (const char* c = row; *c != '\0'; ++c, ++x)
            {
                if (*c == '.')
                {
                    continue;
                }
                const auto paletteIndex = greyed ? PixelIcons::greyed(*c) : colour(*c);
                drawingCtx.fillRect(x, y, x, y, paletteIndex, Gfx::RectFlags::none);
            }
            ++y;
        }
    }

    static constexpr const char* kChatHistoryIcon[] = {
        "..........................",
        ".KKKKKKKKKKKKKKKKK........",
        "KHHHHHHHHHHHHHHHHHK.......",
        "KHmmmmmmmmmmmmHHHHK.......",
        "KHHHHHHHHHHHHHHHHHK.......",
        "KHmmmmmmmmmHHHHHHHK.......",
        "KHHHHHHHHHHHHHHHHHK.......",
        "KHmmmmmmmmmmmmmHHHK.......",
        "KHHHHHHHHHHHHHHHHHK.......",
        ".KKKHHKKKKKKKKKKKKKKKKKK..",
        "...KHKKLLLLLLLLLLLLLLLLLK.",
        "...KKKLLLLLLLLLLLLLLLLLLLK",
        "....KLLYYYYYYYYYYYLLLLLLLK",
        "....KLLLLLLLLLLLLLLLLLLLLK",
        "....KLLYYYYYYYYYLLLLLLLLLK",
        "....KLLLLLLLLLLLLLLLLLLLLK",
        "....KLLYYYYYYYYYYYYYLLLLLK",
        "....KLLLLLLLLLLLLLLLLLLLLK",
        ".....KKKKKKKKKKKKKKKKLLKK.",
        "....................KLK...",
        ".....................KK...",
        "..........................",
        "..........................",
    };

    static constexpr const char* kPlayerBalanceIcon[] = {
        "............KK............",
        "...........KLLK...........",
        "...........KLLK...........",
        "..KKKKKKKKKKKKKKKKKKKKKKK.",
        "..KCCCCCCCCCCCCCCCCCCCCCK.",
        "..KK......KCCK......KK....",
        "..K.K.....KCCK.....K..K...",
        ".K...K....KCCK....K....K..",
        ".K...K....KCCK....K....K..",
        "K.....K...KCCK...K......K.",
        "K.....K...KCCK...K......K.",
        "K..KK.K...KCCK...K.KKKK.K.",
        "K.KLLKK...KCCK...KKBBBBKK.",
        "KKLLLLKK..KCCK..KKKbbbbKKK",
        "KLLYYLLK..KCCK..KBBBBBBBBK",
        "KKKKKKKKK.KCCK.KKKKKKKKKKK",
        ".KcccccK..KCCK..KcccccccK.",
        "..KKKKK...KCCK...KKKKKKK..",
        "..........KCCK............",
        "........KKKCCKKK..........",
        ".......KCCCCCCCCK.........",
        "......KKKKKKKKKKKK........",
        "..........................",
    };

    static constexpr const char* kJumpToPartnerIcon[] = {
        "KKKKKK..............KKKKKK",
        "KKKKKK..............KKKKKK",
        "KK..........KKKK........KK",
        "KK.........KWWWWK.......KK",
        "KK........KWWWWWWK......KK",
        "KK.......KKKKKKKKKK.....KK",
        "..........KZZZZZZK........",
        "..........KZKZZKZK........",
        "..........KZZZZZZK........",
        "..........KZZrrZZK........",
        "...........KZZZZK.........",
        "............KKKK..........",
        ".........KKWWWWWWKK.......",
        "........KWWWWHWWWWWK......",
        ".......KWWWWWHWWWWWWK.....",
        ".......KWWWWWHWWWWWWK.....",
        ".......KWWWWWWWWWWWWK.....",
        "KK.....KWWWWWWWWWWWWK...KK",
        "KK.....KKKKKKKKKKKKKK...KK",
        "KK......................KK",
        "KKKKKK..............KKKKKK",
        "KKKKKK..............KKKKKK",
        "..........................",
    };

    static constexpr const char* kJumpToPingIcon[] = {
        "..........KKKKKK..........",
        ".........KLLLLLLK.........",
        ".........KLLLLLLK.........",
        ".........KLLHLLLK.........",
        ".........KLLLLLLK.........",
        ".........KYYYYYYK.........",
        "..........KKKKKK..........",
        "............KK............",
        "............KK............",
        "............KK............",
        "............KK............",
        "............KK............",
        "...........LKKL...........",
        ".........LLBKKBLL.........",
        ".......LLBBBKKBBBLL.......",
        ".....LLBBBBBBBBBBBBLL.....",
        "...LLBBBBBBbBBBBBBBBBLL...",
        ".LLBBBBBBBBBBBBBBBbBBBBLL.",
        "...LLBBBBBBBBBBBBBBBBLL...",
        ".....LLBBBBbBBBBBBBLL.....",
        ".......LLBBBBBBBBLL.......",
        ".........LLBBBBLL.........",
        "...........LLLL...........",
    };

    static constexpr const char* kDesyncReportIcon[] = {
        "...KKKKKKKKKKKKK..........",
        "...KHHHHHHHHHHHKK.........",
        "...KHmmmmmmmmHHKHK........",
        "...KHHHHHHHHHHHKHHK.......",
        "...KHmmmmmmmHHHKKKKK......",
        "...KHHHHHHHHHHHHHHHK......",
        "...KHmmmmmmmmmmmHHHK......",
        "...KHHHHHHHHHHHHHHHK......",
        "...KHmmmmmmmmHHHHHHK......",
        "...KHHHHHHHHHHHKK..K......",
        "...KHmmmmmmmHHKrrK.K......",
        "...KHHHHHHHHHKrrrrK.......",
        "...KHmmmmmmHKrrKKrrK......",
        "...KHHHHHHHHKrrKKrrK......",
        "...KHmmmmmHKrrrKKrrrK.....",
        "...KHHHHHHHKrrrKKrrrK.....",
        "...KHHHHHHKrrrrrrrrrrK....",
        "...KHHHHHHKrrrrKKrrrrK....",
        "...KHHHHHKrrrrrKKrrrrrK...",
        "...KKKKKKKrrrrrrrrrrrrK...",
        "..........KKKKKKKKKKKKK...",
        "..........................",
        "..........................",
    };

    static constexpr const char* kResyncIcon[] = {
        "..........................",
        ".........KKKKKKKK.........",
        ".......KKBBBBBBBBKK..K....",
        ".....KKBBBBBBBBBBBBKKBK...",
        "....KBBBBKKKKKKKKBBBBBBK..",
        "...KBBBKK........KKBBBBK..",
        "..KBBBK...........KBBBBK..",
        "..KBBK...........KBBBBBK..",
        ".KBBBK..........KKKKKKKK..",
        ".KBBK.....................",
        ".KBBK.....................",
        ".KBBK................KBBK.",
        ".....................KBBK.",
        ".....................KBBK.",
        "..KKKKKKKK..........KBBBK.",
        "..KbbbbbK...........KbbK..",
        "..KbbbbK...........KbbbK..",
        "..KbbbbKK........KKbbbK...",
        "..KbbbbbbKKKKKKKKbbbbK....",
        "...KbKKbbbbbbbbbbbbKK.....",
        "....K..KKbbbbbbbbKK.......",
        ".........KKKKKKKK.........",
        "..........................",
    };

    static constexpr const char* kUpnpIcon[] = {
        "..KK.................KK...",
        "..KK......KK.........KK...",
        "..KK.....KLLK........KK...",
        "..KK....KLLLLK.......KK...",
        "..KK...KLLLLLLK......KK...",
        "..KK..KKKLLLLKKK.....KK...",
        "..KK....KLLLLK.......KK...",
        "..KK....KLLLLK.......KK...",
        "..KK....KLLLLK.......KK...",
        "..KK....KKKKKK.......KK...",
        "..KK.................KK...",
        "..KK.................KK...",
        "..KK.................KK...",
        "KKKKKKKKKKKKKKKKKKKKKKKKKK",
        "KPPPPPPPPPPPPPPPPPPPPPPPPK",
        "KPPPPPPPPPPPPPPPPPPPPPPPPK",
        "KppBBppBBppBBpprrppppSSSpK",
        "KppBBppBBppBBpprrppppSSSpK",
        "KppppppppppppppppppppppppK",
        "KKKKKKKKKKKKKKKKKKKKKKKKKK",
        ".KKK..................KKK.",
        "..........................",
        "..........................",
    };

    void draw(Gfx::DrawingContext& drawingCtx, NetworkIcon icon, int32_t left, int32_t top, bool greyed)
    {
        switch (icon)
        {
            case NetworkIcon::chatHistory: draw(drawingCtx, kChatHistoryIcon, left, top, greyed); break;
            case NetworkIcon::playerBalance: draw(drawingCtx, kPlayerBalanceIcon, left, top, greyed); break;
            case NetworkIcon::jumpToPartner: draw(drawingCtx, kJumpToPartnerIcon, left, top, greyed); break;
            case NetworkIcon::jumpToPing: draw(drawingCtx, kJumpToPingIcon, left, top, greyed); break;
            case NetworkIcon::desyncReport: draw(drawingCtx, kDesyncReportIcon, left, top, greyed); break;
            case NetworkIcon::resync: draw(drawingCtx, kResyncIcon, left, top, greyed); break;
            case NetworkIcon::upnp: draw(drawingCtx, kUpnpIcon, left, top, greyed); break;
        }
    }
}

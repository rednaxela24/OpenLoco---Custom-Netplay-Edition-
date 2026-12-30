#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace OpenLoco::Gfx
{
    class InvalidationGrid
    {
        uint16_t _blockWidth{};
        uint16_t _blockHeight{};
        uint32_t _columnCount{};
        uint32_t _rowCount{};

        std::vector<uint8_t> _blocks;
        uint32_t _screenWidth{};
        uint32_t _screenHeight{};

    public:
        uint32_t getRowCount() const noexcept;

        uint32_t getColumnCount() const noexcept;

        uint32_t getBlockWidth() const noexcept;

        uint32_t getBlockHeight() const noexcept;

        void reset(int32_t width, int32_t height, uint32_t blockWidth, uint32_t blockHeight) noexcept;

        void invalidate(int32_t left, int32_t top, int32_t right, int32_t bottom) noexcept;

        // Whether everything on the screen will be painted anew.
        bool isAllDirty() const
        {
            return !_blocks.empty() && std::find(_blocks.begin(), _blocks.end(), uint8_t{ 0 }) == _blocks.end();
        }

        template<typename F>
        void traverseDirtyCells(F&& func)
        {
            const auto columnCount = _columnCount;
            const auto rowCount = _rowCount;
            const auto blockWidth = _blockWidth;
            const auto blockHeight = _blockHeight;
            auto& blocks = _blocks;

            for (uint32_t column = 0; column < columnCount; column++)
            {
                for (uint32_t row = 0; row < rowCount; row++)
                {
                    const auto rowStartOffset = row * columnCount;
                    if (blocks[rowStartOffset + column] != 0)
                    {
                        uint32_t rowEndOffset = rowStartOffset;
                        uint32_t numRowsDirty = 0;

                        // Count amount of dirty rows at current column.
                        while (true)
                        {
                            if (row + numRowsDirty + 1 >= rowCount || blocks[rowEndOffset + column + columnCount] == 0)
                            {
                                break;
                            }

                            numRowsDirty++;
                            rowEndOffset += columnCount;
                        }

                        // 28.12.2026: take the columns to the right along while they are dirty over the
                        // same rows. At night the whole view is repainted every frame, and its lights
                        // reach across columns: painted one by one, a beam ended in a straight line
                        // where the next column began. One large piece is also painted faster, the
                        // view spreads its columns over all processor cores.
                        const auto columnDirty = [&](uint32_t x) {
                            for (auto rowOffset = rowStartOffset; rowOffset <= rowEndOffset; rowOffset += columnCount)
                            {
                                if (blocks[rowOffset + x] == 0)
                                {
                                    return false;
                                }
                            }
                            return true;
                        };
                        uint32_t columnEnd = column + 1;
                        while (columnEnd < columnCount && columnDirty(columnEnd))
                        {
                            columnEnd++;
                        }

                        // Clear rows at these columns.
                        for (auto rowOffset = rowStartOffset; rowOffset <= rowEndOffset; rowOffset += columnCount)
                        {
                            std::fill(blocks.begin() + rowOffset + column, blocks.begin() + rowOffset + columnEnd, uint8_t{ 0 });
                        }

                        // Convert to pixel coordinates.
                        const auto left = column * blockWidth;
                        const auto top = row * blockHeight;
                        const auto right = columnEnd * blockWidth;
                        const auto bottom = (row + numRowsDirty + 1) * blockHeight;

                        if (left < _screenWidth && top < _screenHeight)
                        {
                            func(left, top, std::min(right, _screenWidth), std::min(bottom, _screenHeight));
                        }
                    }
                }
            }
        }
    };

} // namespace OpenRCT2

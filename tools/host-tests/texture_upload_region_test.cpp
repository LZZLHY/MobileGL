// MobileGL - tools/host-tests/texture_upload_region_test.cpp
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#include "../../MobileGL/MG_Backend/DirectVulkan/Renderer/TextureUploadRegion.h"
#include <iostream>
#include <stdexcept>
using MobileGL::MG_Backend::DirectVulkan::PackTextureUploadRegion;
static void require(bool value) {
    if (!value) throw std::runtime_error("texture upload region mismatch");
}
int main() {
    // Exercise complete rows and slices, including both depth/stencil encodings and RGB stride.
    std::size_t cases = 0;
    for (std::size_t bytes : {1, 2, 3, 4, 6, 8, 12, 16}) {
        std::vector<std::uint8_t> source(7 * 5 * 3 * bytes);
        for (std::size_t i = 0; i < source.size(); ++i)
            source[i] = static_cast<std::uint8_t>(i * 37 + 11);
        for (std::size_t z = 0; z < 3; ++z)
            for (std::size_t y = 0; y < 5; ++y)
                for (std::size_t x = 0; x < 7; ++x) {
                    const std::array<std::size_t, 3> size{7 - x, 5 - y, 3 - z};
                    std::vector<std::uint8_t> actual;
                    require(PackTextureUploadRegion(source.data(), source.size(), {7, 5, 3}, {x, y, z}, size, bytes,
                                                    actual));
                    require(actual.size() == size[0] * size[1] * size[2] * bytes);
                    std::size_t i = 0;
                    for (std::size_t dz = z; dz < 3; ++dz)
                        for (std::size_t dy = y; dy < 5; ++dy)
                            for (std::size_t dx = x; dx < 7; ++dx)
                                for (std::size_t c = 0; c < bytes; ++c)
                                    require(actual[i++] == source[((dz * 5 + dy) * 7 + dx) * bytes + c]);
                    ++cases;
                }
        // Invalid inputs must preserve a previously populated output.
        std::vector<std::uint8_t> original{91, 92, 93}, actual = original;
        require(
            !PackTextureUploadRegion(source.data(), source.size() - 1, {7, 5, 3}, {0, 0, 0}, {1, 1, 1}, bytes, actual));
        require(actual == original);
        require(!PackTextureUploadRegion(source.data(), source.size(), {7, 5, 3}, {7, 0, 0}, {1, 1, 1}, bytes, actual));
        require(actual == original);
        require(!PackTextureUploadRegion(source.data(), source.size(), {7, 5, 3}, {0, 0, 0}, {0, 1, 1}, bytes, actual));
        require(actual == original);
        require(!PackTextureUploadRegion(nullptr, source.size(), {7, 5, 3}, {0, 0, 0}, {1, 1, 1}, bytes, actual));
        require(actual == original);
        require(!PackTextureUploadRegion(source.data(), source.size(), {SIZE_MAX, 5, 3}, {0, 0, 0}, {1, 1, 1}, bytes,
                                         actual));
        require(actual == original);
        cases += 5;
    }
    using namespace MobileGL::MG_Backend::DirectVulkan;
    for (const std::uint32_t block : {1u, 2u, 3u, 4u, 6u, 8u, 12u, 16u}) {
        const auto alignment = TextureCopyAlignment(block);
        for (std::uint64_t cursor = 0; cursor < 64; ++cursor) {
            const auto aligned = AlignTextureCopyOffset(cursor, alignment);
            require(aligned >= cursor && aligned - cursor < alignment && !(aligned % 4) && !(aligned % block));
            ++cases;
        }
    }
    require(AlignTextureCopyOffset(UINT64_MAX - 1, 12) == UINT64_MAX);
    ++cases;
    std::cout << "texture region production helper: " << cases << " cases passed\n";
}

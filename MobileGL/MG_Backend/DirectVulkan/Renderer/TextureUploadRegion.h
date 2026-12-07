// MobileGL - MobileGL/MG_Backend/DirectVulkan/Renderer/TextureUploadRegion.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numeric>
#include <vector>

namespace MobileGL::MG_Backend::DirectVulkan {
    // Pack whole source rows and slices before format conversion. The destination image
    // offset stays in VkBufferImageCopy, including for a deinterleaved depth/stencil upload.
    inline bool PackTextureUploadRegion(const void* source, std::size_t sourceBytes, std::array<std::size_t, 3> full,
                                        std::array<std::size_t, 3> offset, std::array<std::size_t, 3> size,
                                        std::size_t texelBytes, std::vector<std::uint8_t>& out) {
        if (!source || texelBytes == 0) return false;
        std::size_t fullBytes = texelBytes, packedBytes = texelBytes;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (full[axis] == 0 || size[axis] == 0 || offset[axis] > full[axis] ||
                size[axis] > full[axis] - offset[axis])
                return false;
            if (full[axis] > std::numeric_limits<std::size_t>::max() / fullBytes ||
                size[axis] > std::numeric_limits<std::size_t>::max() / packedBytes)
                return false;
            fullBytes *= full[axis];
            packedBytes *= size[axis];
        }
        if (sourceBytes < fullBytes) return false;
        out.resize(packedBytes);
        const auto* input = static_cast<const std::uint8_t*>(source);
        const std::size_t rowBytes = size[0] * texelBytes;
        for (std::size_t z = 0; z < size[2]; ++z) {
            for (std::size_t y = 0; y < size[1]; ++y) {
                const std::size_t src =
                    (((offset[2] + z) * full[1] + offset[1] + y) * full[0] + offset[0]) * texelBytes;
                const std::size_t dst = (z * size[1] + y) * rowBytes;
                std::memcpy(out.data() + dst, input + src, rowBytes);
            }
        }
        return true;
    }

    // Color copies must satisfy both four-byte and format-block offset requirements.
    // The latter is not a power of two for formats such as R8G8B8 or R32G32B32.
    inline std::uint64_t TextureCopyAlignment(std::uint32_t blockBytes) {
        return std::lcm<std::uint64_t>(4, blockBytes ? blockBytes : 1);
    }

    inline std::uint64_t AlignTextureCopyOffset(std::uint64_t offset, std::uint64_t alignment) {
        const auto extra = (alignment - offset % alignment) % alignment;
        if (extra > std::numeric_limits<std::uint64_t>::max() - offset) return UINT64_MAX;
        return offset + extra;
    }
} // namespace MobileGL::MG_Backend::DirectVulkan

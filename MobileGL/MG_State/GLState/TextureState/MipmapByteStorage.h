// MobileGL - MobileGL/MG_State/GLState/TextureState/MipmapByteStorage.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

// MobileGL - demand-zero CPU texture storage
// SPDX-License-Identifier: LGPL-3.0-only
#pragma once

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <utility>

#if defined(__linux__) || defined(__APPLE__) || defined(__OHOS__)
#include <sys/mman.h>
#endif

#include "MG_Util/Types.h"

namespace MobileGL::MG_State::GLState {
    // An owned mip keeps its pixels on the CPU. Large anonymous mappings provide demand-zero storage.
    class MipmapByteStorage {
    public:
        static constexpr SizeT kPageStorageThreshold = 1024 * 1024;

        MipmapByteStorage() = default;
        MipmapByteStorage(const MipmapByteStorage&) = delete;
        MipmapByteStorage& operator=(const MipmapByteStorage&) = delete;

        // Moving a mip transfers the allocation and its release method.
        MipmapByteStorage(MipmapByteStorage&& other) noexcept { Swap(other); }
        MipmapByteStorage& operator=(MipmapByteStorage&& other) noexcept {
            if (this != &other) {
                Release();
                Swap(other);
            }
            return *this;
        }
        ~MipmapByteStorage() { Release(); }

        Uint8* data() noexcept { return m_data; }
        const Uint8* data() const noexcept { return m_data; }
        SizeT size() const noexcept { return m_size; }
        SizeT capacity() const noexcept { return m_capacity; }
        bool empty() const noexcept { return m_size == 0; }

        // Reserve the address range at definition time and preserve the original contents on allocation failure.
        void reserve(SizeT requested) {
            if (requested <= m_capacity) return;
            if (requested > static_cast<SizeT>(std::numeric_limits<std::ptrdiff_t>::max())) throw std::bad_alloc();
            Uint8* replacement = nullptr;
            bool pages = false;
#if defined(__linux__) || defined(__APPLE__) || defined(__OHOS__)
            if (requested >= kPageStorageThreshold) {
                void* mapped = mmap(nullptr, requested, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                if (mapped == MAP_FAILED) throw std::bad_alloc();
                replacement = static_cast<Uint8*>(mapped);
                pages = true;
            }
#endif
            if (!pages) replacement = std::allocator<Uint8>{}.allocate(requested);
            const SizeT retainedSize = m_size;
            if (retainedSize != 0) std::memcpy(replacement, m_data, retainedSize);
            Release();
            m_data = replacement;
            m_capacity = requested;
            m_size = retainedSize;
            m_highWater = retainedSize;
            m_pages = pages;
        }

        // New anonymous pages already contain zeros. Refill the reused high-water range after shrinking.
        void resize(SizeT requested, Uint8 value = 0) {
            reserve(requested);
            if (requested > m_size) {
                const SizeT fillEnd = (m_pages && value == 0) ? std::min(requested, m_highWater) : requested;
                if (fillEnd > m_size) std::memset(m_data + m_size, value, fillEnd - m_size);
                m_highWater = std::max(m_highWater, requested);
            }
            m_size = requested;
        }

        // Expose the allocation strategy for regression tests.
        bool UsesDemandZeroPages() const noexcept { return m_pages; }

    private:
        // Release only this allocation.
        void Release() noexcept {
            if (m_data != nullptr) {
#if defined(__linux__) || defined(__APPLE__) || defined(__OHOS__)
                if (m_pages)
                    munmap(m_data, m_capacity);
                else
#endif
                    std::allocator<Uint8>{}.deallocate(m_data, m_capacity);
            }
            m_data = nullptr;
            m_size = m_capacity = m_highWater = 0;
            m_pages = false;
        }

        // Transfer the address and allocation strategy together.
        void Swap(MipmapByteStorage& other) noexcept {
            std::swap(m_data, other.m_data);
            std::swap(m_size, other.m_size);
            std::swap(m_capacity, other.m_capacity);
            std::swap(m_highWater, other.m_highWater);
            std::swap(m_pages, other.m_pages);
        }

        Uint8* m_data = nullptr;
        SizeT m_size = 0;
        SizeT m_capacity = 0;
        SizeT m_highWater = 0;
        bool m_pages = false;
    };
} // namespace MobileGL::MG_State::GLState

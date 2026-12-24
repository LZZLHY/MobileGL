// MobileGL - MobileGL/MG_Util/OhosWindowTarget.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace MobileGL::MG_Util {
    // The host owns logical size and window lifetime. This optional table is process-local and immutable.
    // Host callbacks cannot wait for the graphics thread or invoke a window-system call.
    struct OhosWindowApi {
        std::uint32_t size;
        std::uint32_t version;
        std::uint64_t (*target)(void*, std::uint32_t*, std::uint32_t*);
        std::uint64_t (*begin)(void*, std::uint64_t);
        void (*end)(std::uint64_t);
    };

    struct OhosWindowTarget {
        std::uint64_t generation = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;

        bool Ready() const { return generation && width && height; }
    };

    inline std::atomic<const OhosWindowApi*> g_ohosWindowApi{nullptr};

    inline bool BindOhosWindowApi(const OhosWindowApi* api) {
        if (!api || api->size < sizeof(OhosWindowApi) || api->version != 1 || !api->target || !api->begin || !api->end)
            return false;
        const OhosWindowApi* empty = nullptr;
        return g_ohosWindowApi.compare_exchange_strong(empty, api) || empty == api;
    }

    inline OhosWindowTarget ReadOhosWindow(void* window) {
        OhosWindowTarget value{};
        const auto* api = g_ohosWindowApi.load(std::memory_order_acquire);
        if (window && api) value.generation = api->target(window, &value.width, &value.height);
        return value;
    }

    // Revocation precedes retirement. The owner can reject a stale target, and a failed or
    // suspended rebuild must still finish its own change without granting a frame.
    class OhosWindowChange {
    public:
        OhosWindowChange(void* window, std::uint64_t generation) {
            m_api = g_ohosWindowApi.load(std::memory_order_acquire);
            if (m_api && window && generation) m_ticket = m_api->begin(window, generation);
        }
        ~OhosWindowChange() {
            if (m_ticket) m_api->end(m_ticket);
        }
        OhosWindowChange(const OhosWindowChange&) = delete;
        OhosWindowChange& operator=(const OhosWindowChange&) = delete;

    private:
        const OhosWindowApi* m_api = nullptr;
        std::uint64_t m_ticket = 0;
    };
} // namespace MobileGL::MG_Util

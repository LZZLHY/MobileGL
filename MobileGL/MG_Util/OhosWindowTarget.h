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
        // Version two also catches a change of presentation ownership without a resize.
        int (*current)(std::uint64_t) = nullptr;
    };

    struct OhosWindowTarget {
        std::uint64_t generation = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;

        bool Ready() const { return generation && width && height; }
    };

    inline std::atomic<const OhosWindowApi*> g_ohosWindowApi{nullptr};

    inline bool BindOhosWindowApi(const OhosWindowApi* api) {
        if (!api || api->size < offsetof(OhosWindowApi, current) || !api->target || !api->begin || !api->end)
            return false;
        if (api->version != 1 && (api->version != 2 || api->size < sizeof(OhosWindowApi) || !api->current))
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
        OhosWindowChange(void* window, OhosWindowTarget target)
            : m_api(g_ohosWindowApi.load(std::memory_order_acquire)), m_window(window), m_target(target) {
            if (m_api && window && target.Ready()) m_ticket = m_api->begin(window, target.generation);
        }

        // A target may change during a capability query or while the device drains.
        // Never borrow the new generation for a rebuild admitted on the old one.
        bool Current() const {
            if (!m_target.generation) return true;
            if (!m_ticket) return false;
            const auto now = ReadOhosWindow(m_window);
            return now.generation == m_target.generation && now.width == m_target.width &&
                   now.height == m_target.height && (m_api->version == 1 || m_api->current(m_ticket));
        }

        ~OhosWindowChange() {
            if (m_ticket) m_api->end(m_ticket);
        }
        OhosWindowChange(const OhosWindowChange&) = delete;
        OhosWindowChange& operator=(const OhosWindowChange&) = delete;

    private:
        const OhosWindowApi* const m_api;
        void* const m_window;
        const OhosWindowTarget m_target;
        std::uint64_t m_ticket = 0;
    };
} // namespace MobileGL::MG_Util

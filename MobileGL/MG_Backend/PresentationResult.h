// MobileGL - MobileGL/MG_Backend/PresentationResult.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#pragma once
#include <cstdint>

namespace MobileGL::MG_Backend {
    enum class PresentationStatus : std::uint32_t {
        Presented,
        Deferred,
        SurfaceLost,
        DeviceLost,
        Failed
    };

    struct PresentationResult {
        PresentationStatus status = PresentationStatus::Failed;
        bool presented = false;
        std::int32_t nativeError = 0;
        std::uint32_t drawableWidth = 0;
        std::uint32_t drawableHeight = 0;
        explicit operator bool() const {
            return status == PresentationStatus::Presented || status == PresentationStatus::Deferred;
        }
    };

    // The public backend table stays shared with remote transports. Only a backend that submits
    // a native frame on this EGL caller's thread may certify its presentation and drawable extent.
    inline thread_local PresentationResult currentPresentation;
    inline thread_local bool hasPresentation = false;
    inline void PublishPresentationResult(PresentationResult result) {
        currentPresentation = result;
        hasPresentation = true;
    }
} // namespace MobileGL::MG_Backend

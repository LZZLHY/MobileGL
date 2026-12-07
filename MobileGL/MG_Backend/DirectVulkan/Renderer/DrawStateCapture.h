// MobileGL - MobileGL/MG_Backend/DirectVulkan/Renderer/DrawStateCapture.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#pragma once
#include "MagmaProgramSource.h"
#include "ProgramFactory.h"

namespace MobileGL::MG_Backend::DirectVulkan {
    // Observe binding attempts before descriptor reuse. Do not upload resources or wait for completion.
    void CaptureProgramBinding(const MagmaProgramSource& program, const ProgramFactory::VkProgramObject& variant,
                               Uint32 frameSlot, VkPipelineBindPoint bindPoint) noexcept;
} // namespace MobileGL::MG_Backend::DirectVulkan

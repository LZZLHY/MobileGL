// MobileGL - MobileGL/MG_Backend/DirectVulkan/Renderer/SwapchainGeometry.h
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vulkan/vulkan_core.h>

namespace MobileGL::MG_Backend::DirectVulkan {
    struct SwapchainGeometry {
        VkExtent2D surfaceExtent;
        VkExtent2D imageExtent;
        VkSurfaceTransformFlagBitsKHR preTransform;
    };

    inline bool IsQuarterTurnSurfaceTransform(VkSurfaceTransformFlagBitsKHR transform) {
        return transform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
               transform == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
    }

    // Only OHOS reports the allocated NativeWindow buffer back as the surface extent.
    enum class SurfaceExtentSource {
        Window,
        AllocatedBuffer
    };
#if defined(VK_USE_PLATFORM_OHOS)
    constexpr auto kPlatformExtentSource = SurfaceExtentSource::AllocatedBuffer;
#else
    constexpr auto kPlatformExtentSource = SurfaceExtentSource::Window;
#endif

    inline SwapchainGeometry ChooseSwapchainGeometry(const VkSurfaceCapabilitiesKHR& caps, VkExtent2D requested,
                                                     bool preferIdentity,
                                                     SurfaceExtentSource extentSource = kPlatformExtentSource,
                                                     const SwapchainGeometry* previous = nullptr) {
        const bool driverDefined = caps.currentExtent.width == UINT32_MAX || caps.currentExtent.height == UINT32_MAX;
        VkExtent2D surface = caps.currentExtent;
        // A window can omit its EGL dimensions. On a same-target rebuild only the live chain
        // identifies the buffer OHOS is echoing. An initial request can be stale after a resize.
        const bool transposedEcho = extentSource == SurfaceExtentSource::AllocatedBuffer && !preferIdentity &&
                                    !driverDefined && IsQuarterTurnSurfaceTransform(caps.currentTransform) &&
                                    surface.width != surface.height &&
                                    (previous ? IsQuarterTurnSurfaceTransform(previous->preTransform) &&
                                                    surface.width == previous->imageExtent.width &&
                                                    surface.height == previous->imageExtent.height
                                              : surface.width == requested.height && surface.height == requested.width);
        if (driverDefined || transposedEcho) {
            const auto logical = transposedEcho && previous ? previous->surfaceExtent : requested;
            surface.width = std::clamp(logical.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            surface.height = std::clamp(logical.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        const auto transform = preferIdentity && (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                                   ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                                   : caps.currentTransform;
        auto image = surface;
        if (IsQuarterTurnSurfaceTransform(transform)) {
            std::swap(image.width, image.height);
        }
        return {surface, image, transform};
    }

    inline bool SwapchainSurfaceChanged(const VkSurfaceCapabilitiesKHR& caps, VkExtent2D builtFrom,
                                        VkSurfaceTransformFlagBitsKHR observedTransform,
                                        VkSurfaceTransformFlagBitsKHR builtPreTransform,
                                        SurfaceExtentSource extentSource = kPlatformExtentSource) {
        // Variable extents leave the size to the app; orientation can still change independently.
        if (caps.currentTransform != observedTransform) return true;
        if (caps.currentExtent.width == UINT32_MAX || caps.currentExtent.height == UINT32_MAX) return false;
        if (caps.currentExtent.width == builtFrom.width && caps.currentExtent.height == builtFrom.height) {
            return false;
        }
        // The quarter-turn buffer is reported in the transposed surface space. Treat that echo
        // as unchanged only while the pre-transform that created the buffer is still live.
        if (extentSource == SurfaceExtentSource::AllocatedBuffer && IsQuarterTurnSurfaceTransform(builtPreTransform) &&
            caps.currentExtent.width == builtFrom.height && caps.currentExtent.height == builtFrom.width) {
            return false;
        }
        return true;
    }
} // namespace MobileGL::MG_Backend::DirectVulkan

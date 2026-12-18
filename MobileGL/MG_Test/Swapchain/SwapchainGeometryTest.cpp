// MobileGL - MobileGL/MG_Test/Swapchain/SwapchainGeometryTest.cpp
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#include <gtest/gtest.h>

#include <MG_Backend/DirectVulkan/Renderer/SwapchainGeometry.h>

namespace MobileGL::MG_Backend::DirectVulkan {
    namespace {
        constexpr auto buffer = SurfaceExtentSource::AllocatedBuffer;

        VkSurfaceCapabilitiesKHR WindowCaps() {
            VkSurfaceCapabilitiesKHR caps{};
            caps.currentExtent = {2688, 1216};
            caps.minImageExtent = {1, 1};
            caps.maxImageExtent = {4096, 4096};
            caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
            caps.supportedTransforms = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR |
                                       VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
            return caps;
        }

        TEST(SwapchainGeometry, ModeChangesKeepWindowExtentWithoutEglDimensions) {
            auto caps = WindowCaps();
            // Window callers can omit both dimensions. The renderer bounds that request to one.
            const VkExtent2D unspecified{1, 1};
            auto built = ChooseSwapchainGeometry(caps, unspecified, false, buffer);
            for (int i = 0; i < 8; ++i) {
                caps.currentExtent = built.imageExtent;
                if (i == 4) caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
                built = ChooseSwapchainGeometry(caps, unspecified, false, buffer, &built);
                EXPECT_EQ(built.surfaceExtent.width, 2688u);
                EXPECT_EQ(built.surfaceExtent.height, 1216u);
                EXPECT_EQ(built.imageExtent.width, 1216u);
                EXPECT_EQ(built.imageExtent.height, 2688u);
                EXPECT_EQ(built.preTransform, caps.currentTransform);
            }
        }

        TEST(SwapchainGeometry, ResizedTargetSupersedesInitialRequest) {
            auto caps = WindowCaps();
            const VkExtent2D start = caps.currentExtent;
            const auto first = ChooseSwapchainGeometry(caps, start, false, buffer);
            caps.currentExtent = {2016, 912};
            const auto resized = ChooseSwapchainGeometry(caps, start, false, buffer, &first);
            caps.currentExtent = resized.imageExtent;
            const auto next = ChooseSwapchainGeometry(caps, start, false, buffer, &resized);
            EXPECT_EQ(next.surfaceExtent.width, 2016u);
            EXPECT_EQ(next.surfaceExtent.height, 912u);
            caps.currentExtent = first.imageExtent;
            const auto changed = ChooseSwapchainGeometry(caps, start, false, buffer, &next);
            EXPECT_EQ(changed.surfaceExtent.width, 1216u);
            EXPECT_EQ(changed.surfaceExtent.height, 2688u);
        }

        TEST(SwapchainGeometry, EchoRequiresTheSameRotatedWindow) {
            auto caps = WindowCaps();
            const auto first = ChooseSwapchainGeometry(caps, {1, 1}, false, buffer);
            caps.currentExtent = first.imageExtent;
            const auto fresh = ChooseSwapchainGeometry(caps, {1, 1}, false, buffer);
            EXPECT_EQ(fresh.surfaceExtent.width, 1216u);
            EXPECT_EQ(
                ChooseSwapchainGeometry(caps, {1, 1}, false, SurfaceExtentSource::Window, &first).surfaceExtent.width,
                1216u);
            caps.currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
            const auto upright = ChooseSwapchainGeometry(caps, {1, 1}, false, buffer, &first);
            EXPECT_EQ(upright.surfaceExtent.width, 1216u);
            caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
            caps.currentExtent = {2688, 1216};
            const auto turn = ChooseSwapchainGeometry(caps, upright.surfaceExtent, false, buffer, &upright);
            EXPECT_EQ(turn.surfaceExtent.width, 2688u);
            EXPECT_EQ(turn.surfaceExtent.height, 1216u);
        }
    } // namespace
} // namespace MobileGL::MG_Backend::DirectVulkan

// MobileGL - MobileGL/MG_Test/Swapchain/SwapchainGeometryTest.cpp
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

#include <gtest/gtest.h>

#include <MG_Backend/DirectVulkan/Renderer/SwapchainGeometry.h>
#include <MG_Util/OhosWindowTarget.h>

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

        TEST(SwapchainGeometry, RebuildRejectsLostOrReplacedWindow) {
            using namespace MG_Util;
            struct Owner {
                OhosWindowTarget target{7, 800, 480};
                unsigned starts = 0, ends = 0;
                bool authorized = true;
            };
            static Owner owner;
            owner = {};
            static const OhosWindowApi api{sizeof(OhosWindowApi),
                                           2,
                                           [](void*, std::uint32_t* w, std::uint32_t* h) {
                                               *w = owner.target.width;
                                               *h = owner.target.height;
                                               return owner.target.generation;
                                           },
                                           [](void*, std::uint64_t generation) -> std::uint64_t {
                                               ++owner.starts;
                                               return generation == owner.target.generation ? 9 : 0;
                                           },
                                           [](std::uint64_t ticket) {
                                               EXPECT_EQ(ticket, 9u);
                                               ++owner.ends;
                                           },
                                           [](std::uint64_t ticket) -> int { return owner.authorized && ticket == 9; }};
            // The API is process-wide. Restore the test boundary even when an assertion stops this case.
            struct Restore {
                const OhosWindowApi* saved;
                ~Restore() { g_ohosWindowApi.store(saved); }
            } restore{g_ohosWindowApi.exchange(&api)};
            const auto initial = ReadOhosWindow(&owner);
            {
                OhosWindowChange live(&owner, initial);
                EXPECT_TRUE(live.Current());
                owner.authorized = false;
                EXPECT_FALSE(live.Current());
                owner.authorized = true;
                ++owner.target.generation;
                EXPECT_FALSE(live.Current());
            }
            {
                OhosWindowChange refused(&owner, initial);
                EXPECT_FALSE(refused.Current());
                OhosWindowChange parked(nullptr, {});
                EXPECT_TRUE(parked.Current());
            }
            EXPECT_EQ(owner.starts, 2u);
            EXPECT_EQ(owner.ends, 1u);
        }

        TEST(SwapchainGeometry, ManagedRotationUsesTheLiveLogicalTarget) {
            auto caps = WindowCaps();
            caps.currentExtent = {1320, 2848};
            SwapchainGeometry wide{}, tall{};
            ASSERT_TRUE(ChooseManagedGeometry(caps, {2848, 1320}, wide));
            ASSERT_TRUE(ChooseManagedGeometry(caps, {1320, 2848}, tall));
            EXPECT_EQ(wide.imageExtent.width, 1320u);
            EXPECT_EQ(wide.imageExtent.height, 2848u);
            EXPECT_EQ(tall.imageExtent.width, 2848u);
            EXPECT_EQ(tall.imageExtent.height, 1320u);
            EXPECT_FALSE(MatchesManagedGeometry(wide, tall));
            caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
            SwapchainGeometry reversed{};
            ASSERT_TRUE(ChooseManagedGeometry(caps, wide.surfaceExtent, reversed));
            EXPECT_FALSE(MatchesManagedGeometry(wide, reversed));
            EXPECT_TRUE(MatchesManagedGeometry(reversed, reversed));
        }

        TEST(SwapchainGeometry, CheckImageLimitsAfterRotation) {
            auto caps = WindowCaps();
            caps.maxImageExtent = {1400, 3000};
            SwapchainGeometry selected{};
            ASSERT_TRUE(ChooseManagedGeometry(caps, {2848, 1320}, selected));
            EXPECT_FALSE(ChooseManagedGeometry(caps, {1320, 2848}, selected));
            caps.currentExtent = {UINT32_MAX, UINT32_MAX};
            EXPECT_TRUE(ChooseManagedGeometry(caps, {2136, 990}, selected));
            EXPECT_FALSE(ChooseManagedGeometry(caps, {0, 990}, selected));
            caps.currentExtent = {0, 0};
            EXPECT_FALSE(ChooseManagedGeometry(caps, {2136, 990}, selected));
            caps.currentExtent = {990, 2136};
            caps.supportedTransforms = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
            EXPECT_FALSE(ChooseManagedGeometry(caps, {2136, 990}, selected));
            caps.currentTransform = VK_SURFACE_TRANSFORM_HORIZONTAL_MIRROR_BIT_KHR;
            caps.supportedTransforms |= caps.currentTransform;
            EXPECT_FALSE(ChooseManagedGeometry(caps, {2136, 990}, selected));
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

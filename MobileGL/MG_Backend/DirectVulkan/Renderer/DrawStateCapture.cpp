// MobileGL - MobileGL/MG_Backend/DirectVulkan/Renderer/DrawStateCapture.cpp
// Copyright (c) 2025-2026 MobileGL-Dev
// Licensed under the GNU Lesser General Public License v3.0:
//   https://www.gnu.org/licenses/gpl-3.0.txt
//   https://www.gnu.org/licenses/lgpl-3.0.txt
// SPDX-License-Identifier: LGPL-3.0-only
// End of Source File Header

// Opt-in capture of bounded CPU state at the actual descriptor-bind boundary. No GPU readback. The first caller owns
// sampling. At most 64 matches and 4 MiB are retained after warm-up.
#include "DrawStateCapture.h"
#include "Config.h"
#include <MG_Backend/MGPipe/PipeInputs.h>
#include <chrono>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace MobileGL::MG_Backend::DirectVulkan {
    namespace {
        constexpr SizeT kByteBudget = 4 * 1024 * 1024;
        constexpr SizeT kUboBudget = 16 * 1024;
        // The snapshot owns its bytes; the mutex serializes the capture, not GL contexts.
        struct CaptureState {
            std::mutex mutex;
            std::thread::id owner;
            Bool claimed = false;
            std::atomic_bool stopped{false};
            Uint64 attempts = 0, matches = 0;
            Uint32 records = 0;
            String bytes;
            std::set<std::pair<Uint64, Uint32>> dictionaries;
        };
        CaptureState& State() {
            static CaptureState value;
            return value;
        }

        // Escape control bytes in selected diagnostic strings.
        void Quote(std::ostream& out, const String& value) {
            constexpr char hex[] = "0123456789abcdef";
            out << '"';
            for (unsigned char c : value) {
                if (c == '"' || c == '\\')
                    out << '\\' << static_cast<char>(c);
                else if (c < 32)
                    out << "\\u00" << hex[c >> 4] << hex[c & 15];
                else
                    out << static_cast<char>(c);
            }
            out << '"';
        }
        // Preserve non-finite values without emitting invalid JSON.
        void Number(std::ostream& out, Float value) {
            if (std::isfinite(value))
                out << std::setprecision(9) << value;
            else
                Quote(out, std::isnan(value) ? "nan" : value > 0 ? "+inf" : "-inf");
        }
        void Hex(std::ostream& out, const void* data, SizeT size) {
            constexpr char digits[] = "0123456789abcdef";
            out << '"';
            const auto* p = static_cast<const Uint8*>(data);
            for (SizeT i = 0; i < size; ++i)
                out << digits[p[i] >> 4] << digits[p[i] & 15];
            out << '"';
        }
        // Read the handle generation already bound by the backend, without allocating a resource.
        void Handle(std::ostream& out, MG_Pipe::MGPipeHandle h) {
            if (MG_Pipe::MGPipeHandleIsNull(h))
                out << "null";
            else
                out << '[' << h.Slot << ',' << h.Gen << ']';
        }
        void Framebuffer(std::ostream& out, const MG_Pipe::MGPipeApplierState& server, MG_Pipe::MGPipeHandle h) {
            if (MG_Pipe::MGPipeHandleIsNull(h) || h.Slot >= server.FramebufferRecords.size()) {
                out << "null";
                return;
            }
            const auto& record = server.FramebufferRecords[h.Slot];
            if (!record.Live || record.Gen != h.Gen) {
                out << "null";
                return;
            }
            out << "{\"handle\":";
            Handle(out, h);
            out << ",\"extent\":[" << record.State.Width << ',' << record.State.Height
                << "],\"layers\":" << record.State.Layers << ",\"samples\":" << record.State.Samples << '}';
        }
        // Filter by linked uniform name rather than application or program number.
        Bool Matches(const MagmaProgramSource& program) {
            const String& filters = MG_Config::Features.DrawCaptureMatch;
            SizeT start = 0;
            for (Uint i = 0; i < 8 && start < filters.size(); ++i) {
                const auto end = filters.find(',', start);
                const auto name = filters.substr(start, end == String::npos ? String::npos : end - start);
                if (!name.empty() && program.GetUniformLocation(name) >= 0) return true;
                if (end == String::npos) break;
                start = end + 1;
            }
            return false;
        }
        // Write once, without replacing a prior capture or changing the draw result.
        void Finish(CaptureState& state, const char* reason) {
            state.stopped = true;
            std::ostringstream tail;
            tail << "{\"kind\":\"end\",\"reason\":\"" << reason << "\",\"records\":" << state.records
                 << ",\"bindAttempts\":" << state.attempts << ",\"matched\":" << state.matches
                 << ",\"completeFrames\":false}\n";
            state.bytes += tail.str();
            FILE* file = std::fopen(MG_Config::Features.DrawCapturePath.c_str(), "wx");
            if (!file) {
                MGLOG_W("DRAW_CAPTURE could not exclusively create output");
                return;
            }
            const auto written = std::fwrite(state.bytes.data(), 1, state.bytes.size(), file);
            const int closed = std::fclose(file);
            MGLOG_I("DRAW_CAPTURE end records=%u bytes=%zu written=%zu close=%d reason=%s", state.records,
                    state.bytes.size(), written, closed, reason);
        }
    } // namespace

    void CaptureProgramBinding(const MagmaProgramSource& program, const ProgramFactory::VkProgramObject& variant,
                               Uint32 frameSlot, VkPipelineBindPoint bindPoint) noexcept {
        const auto& config = MG_Config::Features;
        if (!config.DrawCapture || config.DrawCapturePath.empty() || config.DrawCaptureMatch.empty() ||
            config.DrawCaptureMatch.size() > 512)
            return;
        try {
            auto& state = State();
            const std::lock_guard<std::mutex> guard(state.mutex);
            if (state.stopped) return;
            if (!state.claimed) {
                state.owner = std::this_thread::get_id();
                state.claimed = true;
            }
            if (state.owner != std::this_thread::get_id()) return;
            ++state.attempts;
            if (!Matches(program)) return;
            ++state.matches;
            if (state.matches == 1)
                MGLOG_I("DRAW_CAPTURE first match program=%u skip=%u count=%u", program.GetExternalIndex(),
                        config.DrawCaptureSkip, config.DrawCaptureCount);
            if (state.matches <= config.DrawCaptureSkip) return;
            if (state.bytes.empty())
                state.bytes = "{\"kind\":\"header\",\"schema\":\"mobilegl-pipe-binding-capture-v2\",\"scope\":"
                              "\"selected uniform-bind attempts; no GPU readback or complete-frame claim\"}\n";
            std::ostringstream out;
            out.imbue(std::locale::classic());
            const auto& server = MG_Pipe::MGPipeApplier();
            out << "{\"kind\":\"uniform_bind_attempt\",\"sequence\":" << state.attempts << ",\"epochMs\":"
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count()
                << ",\"frameSlot\":" << frameSlot << ",\"bindPoint\":" << Int(bindPoint)
                << ",\"program\":" << program.GetExternalIndex() << ",\"life\":" << program.GetLifetimeId()
                << ",\"link\":" << program.GetLinkVersion() << ",\"uboVersion\":" << program.GetUBOContentVersion()
                << ",\"variantHash\":" << variant.hash;
            const auto key = std::make_pair(program.GetLifetimeId(), program.GetLinkVersion());
            if (state.dictionaries.insert(key).second) {
                // Use the stage digests of the modules the backend received in its program archive.
                out << ",\"linkedShaderCount\":" << program.GetGeneratedSpirv().size();
            }
            out << ",\"modules\":[";
            Bool first = true;
            for (const auto& digest : variant.stageSpirvDigests) {
                if (!first) out << ',';
                first = false;
                out << "[" << digest.stage << ',' << digest.wordCount << ',' << digest.hash << ']';
            }
            out << ']';
            const auto uboBytes = program.GetUBOSize();
            const auto* uboData = program.GetUBOData();
            out << ",\"uboSize\":" << uboBytes << ",\"uboHex\":";
            if (uboData)
                Hex(out, uboData, std::min<SizeT>(uboBytes, kUboBudget));
            else
                out << "null";
            out << ",\"uniforms\":[";
            first = true;
            SizeT uniformCount = 0;
            for (const auto& [name, location] : program.CaptureUniformLocations()) {
                if (uniformCount >= 128) break;
                if (!program.IsValidUniformLocation(location)) continue;
                if (!first) out << ',';
                first = false;
                out << "{\"name\":";
                Quote(out, name);
                out << ",\"location\":" << location << ",\"type\":" << program.GetUniformType(location)
                    << ",\"offset\":" << program.CaptureUniformOffset(location) << '}';
                ++uniformCount;
            }
            out << "],\"samplerBindings\":[";
            first = true;
            for (auto binding : variant.activeBindings) {
                if (binding >= variant.bindingKinds.size() ||
                    variant.bindingKinds[binding] != ProgramFactory::DescriptorBindingKind::CombinedImageSampler)
                    continue;
                if (binding >= variant.samplerUniformLocationByBinding.size() ||
                    binding >= variant.samplerTextureTargetByBinding.size())
                    continue;
                const auto location = variant.samplerUniformLocationByBinding[binding];
                if (!program.IsValidUniformLocation(location)) continue;
                if (!first) out << ',';
                first = false;
                const auto unit = program.GetUniformSamplerOrImageUnitIndex(location);
                out << "{\"binding\":" << binding << ",\"location\":" << location << ",\"unit\":" << unit
                    << ",\"element0Only\":true,\"texture\":";
                if (unit >= 0 && static_cast<SizeT>(unit) < server.BoundSamplerViews.size()) {
                    const auto& view = server.BoundSamplerViews[unit];
                    Handle(out, view.Texture);
                    out << ",\"view\":";
                    Handle(out, view.View);
                    out << ",\"overrideSampler\":";
                    Handle(out, server.BoundSamplerStates[unit]);
                    if (!MG_Pipe::MGPipeHandleIsNull(view.Texture) &&
                        view.Texture.Slot < server.TextureResources.size()) {
                        const auto& tex = server.TextureResources[view.Texture.Slot];
                        if (tex.Live && tex.Gen == view.Texture.Gen)
                            out << ",\"size\":[" << tex.Desc.Width << ',' << tex.Desc.Height << ',' << tex.Desc.Depth
                                << "],\"format\":" << tex.Desc.InternalFormat << ",\"serial\":" << tex.Serial;
                    }
                } else
                    out << "null";
                out << '}';
            }
            out << ']';
            if (bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS && MG_Pipe::gPipeInputs->IsLive()) {
                out << ",\"readFbo\":";
                Framebuffer(out, server, server.BoundFramebuffer[SizeT(MG_Pipe::MGPipeFramebufferTarget::Read)]);
                out << ",\"drawFbo\":";
                Framebuffer(out, server, server.BoundFramebuffer[SizeT(MG_Pipe::MGPipeFramebufferTarget::Draw)]);
                const auto& inputs = *MG_Pipe::gPipeInputs;
                const auto v = inputs.GetViewportIndexed(0);
                out << ",\"viewport\":[";
                Number(out, v.x());
                out << ',';
                Number(out, v.y());
                out << ',';
                Number(out, v.z());
                out << ',';
                Number(out, v.w());
                out << ']';
                out << ",\"depthTest\":" << (inputs.IsCapabilityEnabled(CapabilityInput::DepthTest) ? "true" : "false")
                    << ",\"depthWrite\":" << (inputs.GetDepthMask() ? "true" : "false")
                    << ",\"depthFunc\":" << Int(inputs.GetDepthFunc())
                    << ",\"blend\":" << (inputs.IsCapabilityEnabled(CapabilityInput::Blend) ? "true" : "false");
            }
            out << ",\"partialUniforms\":"
                << ((program.CaptureUniformLocations().size() > 128 || uboBytes > kUboBudget) ? "true" : "false")
                << "}\n";
            const String record = out.str();
            if (record.size() > kByteBudget - 512 - state.bytes.size()) {
                Finish(state, "byte-budget");
                return;
            }
            state.bytes += record;
            ++state.records;
            if (state.records >= config.DrawCaptureCount) Finish(state, "sample-count");
        }
        catch (...) {
            // The C ABI must not propagate diagnostic allocation or formatting failures.
            State().stopped = true;
            MGLOG_W("DRAW_CAPTURE stopped after diagnostic exception");
        }
    }
} // namespace MobileGL::MG_Backend::DirectVulkan

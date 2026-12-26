// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// EffectRenderer::mark_glow: the strips and quads that write the frame's alpha, drawn again into it
// alone by how far they are above 0x80 (docs/port/SCREEN_EFFECTS.md, The marked glow).

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "common/log.h"
#include "polaris/core/frame/raster_pass.h"
#include "polaris/features/direct/direct.h"
#include "polaris/features/effects/effect_state.h"
#include "polaris/features/effects/effects.h"
#include "polaris/gpu/device.h"
#include "polaris/gpu/draw_state.h"
#include "polaris/gpu/slots.h"
#include "polaris/gpu/submit.h"
#include "polaris/gpu/target.h"
#include "polaris/gpu/texture.h"
#include "renderer_shaders.h"

namespace openrac::renderer {
namespace {

// The least vertex alpha that can glow: times a texture's 0xFF it is just under 0x80.
constexpr std::uint32_t kLeastAlpha = 0x41;

// Whether any draw of `state` writes the target's alpha.
bool writes_alpha(const EffectPasses& passes) {
    return std::any_of(
        passes.pass.begin(), passes.pass.begin() + passes.count, [](const EffectPass& pass) {
            return (pass.colour_writes & kWriteAlpha) != 0;
        }
    );
}

// Whether a vertex colour can glow.
bool bright(std::uint32_t rgba) {
    return (rgba >> 24) >= kLeastAlpha;
}

}  // namespace

bool EffectRenderer::build_glow_shader() {
    // Built once, by the first effect that may glow.
    if (m_glow_shader.id() != 0 || m_glow_tried) {
        return m_glow_shader.id() != 0;
    }

    std::string error;

    m_glow_tried = true;

    // Without it the effects add no glow.
    if (!m_glow_shader
             .build("effect glow marks", shaders::effect_vert, shaders::effect_glow_frag, error)) {
        log::warn("effects add no glow: {}", error);
        m_glow_shader.release();
        return false;
    }

    return true;
}

void EffectRenderer::collect_glow(const FrameInput& input, RenderState& state) {
    m_vertices.clear();
    m_glow_marks.clear();

    const std::vector<TextureHandle> images = image_textures(input, state);

    const auto add = [&](const EffectState& material,
                         EffectTexture texture,
                         bool untextured,
                         bool quad,
                         std::size_t first) {
        // A texture that is not there leaves the draw out, as in the colour pass.
        if (!untextured && texture == EffectTexture{}) {
            m_vertices.resize(first);
            return;
        }

        // The game's cut left nothing of it, as when it lies behind the camera: a pass with nothing
        // but such strips would have no vertices to read.
        if (m_vertices.size() == first) {
            log::verbose("glow: a strip that is cut whole is left out");
            return;
        }

        m_glow_marks.push_back(
            {&material,
             texture,
             untextured,
             quad,
             static_cast<int>(first),
             static_cast<int>(m_vertices.size() - first)}
        );
    };

    // The strips this part draws.
    for (const EffectStrip& strip : input.strips) {
        // What the game's shadows came after glows no more, and a copy of the frame has no alpha
        // of its own.
        if (strip.count < 3
            || static_cast<std::size_t>(strip.first) + strip.count > input.strip_vertices.size()
            || !draws(strip) || strip.frame_copy
            || (strip.before_mobys && !input.world_glow.background)) {
            continue;
        }

        const std::span<const EffectVertex> corners =
            input.strip_vertices.subspan(strip.first, strip.count);

        // Most strips leave the frame's alpha, or are too faint.
        if (!writes_alpha(glow_passes(strip.state))
            || std::ranges::none_of(corners, bright, &EffectVertex::rgba)) {
            continue;
        }

        const std::size_t first = m_vertices.size();
        const bool pictured = strip.image != 0 && strip.image <= images.size();

        append_strip_triangles(strip, input, state);
        add(strip.state,
            {.image = !strip.untextured && pictured ? images[strip.image - 1] : 0},
            strip.untextured,
            false,
            first);
    }

    // The quads this part draws; the sky's never glow.
    for (const EffectQuad& quad : input.effects) {
        // The same tests.
        if (quad.sky || quad.frame_copy || !draws(quad, input)
            || !writes_alpha(glow_passes(quad.state)) || std::ranges::none_of(quad.rgba, bright)) {
            continue;
        }

        const std::size_t first = m_vertices.size();
        const EffectTexture texture = quad_texture(quad, images, state);

        // Two triangles, 0 1 2 and 1 2 3.
        for (const int k : {0, 1, 2, 1, 2, 3}) {
            std::array<float, 2> st{quad.st[k][0], quad.st[k][1]};

            // A panel is read at a place of its own.
            if (texture.drawn != 0) {
                st = offscreen_target_st(quad.texture, st[0], st[1]);
            }

            m_vertices.push_back(vertex_of(
                {quad.corner[k][0],
                 quad.corner[k][1],
                 quad.corner[k][2],
                 st[0],
                 st[1],
                 quad.rgba[k]}
            ));
        }

        add(quad.state, texture, quad.untextured, true, first);
    }
}

EffectPasses EffectRenderer::glow_passes(const EffectState& state) {
    return effect_passes(state.alpha_test, false, state.colour_writes, true);
}

void EffectRenderer::draw_glow_mark(const GlowMark& mark, RenderState& state) {
    const EffectGpuState wanted = effect_gpu_state(*mark.state);
    const Shader& shader = m_glow_shader;
    float scale = 0.5f;

    // Its texture, sampled as the colour pass samples it.
    if (!mark.untextured) {
        const bool drawn = mark.texture.drawn != 0;
        const unsigned texture =
            drawn ? mark.texture.drawn : state.textures.gpu_texture(mark.texture.image);
        const auto wrap = [drawn](bool repeat) {
            return repeat && !drawn ? gpu::Wrap::Repeat : gpu::Wrap::Clamp;
        };

        gpu::use_texture(0, texture);
        gpu::set_wrap(texture, wrap(wanted.repeat_s), wrap(wanted.repeat_t));

        // A picture of the pool in the material's filter.
        if (!drawn) {
            const bool chain = wanted.mipmap && state.textures.has_mipmaps(mark.texture.image);
            const bool linear = wanted.min_filter == gpu::Filter::Linear;

            gpu::set_filter(texture, wanted.mag_filter, minify_filter(chain, linear));
            scale =
                state.textures.alpha_scale(mark.texture.image) == AlphaScale::Full ? 0.5f : 1.0f;
        }
    }

    shader.set("textured", mark.untextured ? 0 : 1);
    shader.set("tcc", wanted.tcc);
    shader.set("tfx", wanted.tfx);
    shader.set("tex_alpha_scale", scale);
    shader.set("alpha_ref", static_cast<float>(mark.state->alpha_test.reference));
    shader.set("near_cut", mark.quad ? 1 : 0);

    const EffectPasses passes = glow_passes(*mark.state);

    // Each draw of the material that writes the alpha.
    for (std::size_t i = 0; i < passes.count; ++i) {
        const EffectPass& pass = passes.pass[i];

        // The others leave the frame's alpha.
        if ((pass.colour_writes & kWriteAlpha) == 0) {
            continue;
        }

        shader.set("alpha_test", pass.alpha_test);
        shader.set("alpha_keep_failing", pass.keep_failing ? 1 : 0);
        gpu::set_draw_state({.channels = gpu::kAlpha, .depth = wanted.depth});
        gpu::draw_vertices(gpu::Topology::Triangles, mark.first, mark.count);
        ++state.stats.draw_calls;
        state.stats.triangles += static_cast<std::uint64_t>(mark.count / 3);
    }
}

void EffectRenderer::mark_glow(const FrameInput& input, RenderState& state) {
    collect_glow(input, state);

    // Most frames have few, and most parts none.
    if (m_glow_marks.empty() || !build_glow_shader()) {
        return;
    }

    // Buffers of its own: the colour pass's may still be read.
    m_glow_stream.write(gpu::bytes_of(m_vertices), gpu::Usage::Stream);

    // The inputs are made with the buffer.
    if (m_glow_inputs.id() == 0) {
        make_inputs(m_glow_inputs, m_glow_stream);
    }

    std::vector<RasterTexture> textures;

    // What the draws sample, each once.
    for (const GlowMark& mark : m_glow_marks) {
        RasterTexture texture{mark.texture.drawn};

        // A picture of the pool, made if it is not there yet.
        if (mark.texture.image != 0) {
            const auto [name, mips] = state.textures.prepare_draw_texture(mark.texture.image);

            texture = {name, mips};
        }

        // An untextured one samples nothing.
        if (texture.name != 0
            && std::ranges::find(textures, texture.name, &RasterTexture::name) == textures.end()) {
            textures.push_back(texture);
        }
    }

    const RasterBuffer geometry{m_glow_stream.id(), m_vertices.size() * sizeof(Vertex)};
    const bool clamp = !input.depth_clamp && gpu::limits().depth_clamp;

    raster_pass(
        "effect glow marks",
        state.target,
        {{&geometry, 1}, textures, ColourAttachments::ColourDepthRead},
        [&] {
            gpu::set_target(state.target);

            // As the colour pass (DrawPass::begin): nothing is cut at the far plane.
            if (clamp) {
                gpu::set_depth_clamp(true);
            }

            m_glow_shader.use();
            m_glow_shader
                .set("view_projection", multiply(input.camera.projection, input.camera.view));
            m_glow_shader.set("view", input.camera.view);
            gpu::use_inputs(m_glow_inputs.id());

            // In the order the game drew them: the last to write a pixel's alpha has it.
            for (const GlowMark& mark : m_glow_marks) {
                draw_glow_mark(mark, state);
            }

            // As it was before.
            if (clamp) {
                gpu::set_depth_clamp(false);
            }
        }
    );
}

}  // namespace openrac::renderer

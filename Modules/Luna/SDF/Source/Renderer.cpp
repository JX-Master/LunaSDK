/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file Renderer.cpp
* @author JXMaster
* @date 2026/12/7
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_SDF_API LUNA_EXPORT
#include "Internal.hpp"
#include <SDFVS.hpp>
#include <SDFPS.hpp>
#include <algorithm>
#include <cmath>

namespace Luna::SDF
{
    namespace
    {
        static_assert(sizeof(SDFInstance) == sizeof(f32) * 10);
        static_assert(sizeof(SDFState) == sizeof(f32) * 12);
        static_assert(MAX_COLOR_FLOATS <= 0x7FF);
        struct SDFFrameBuffer { Float4x4U surface_to_clip; };
        bool finite_rect(const RectF& rect)
        {
            return std::isfinite(rect.offset_x) && std::isfinite(rect.offset_y) &&
                std::isfinite(rect.width) && std::isfinite(rect.height) &&
                std::isfinite(rect.offset_x + rect.width) && std::isfinite(rect.offset_y + rect.height);
        }
        bool visible(const RectF& rect) { return rect.width > 0.0f && rect.height > 0.0f; }
        RectF expand(const RectF& rect, const Float4U& outsets)
        {
            return RectF(rect.offset_x - outsets.x, rect.offset_y - outsets.y,
                rect.width + outsets.x + outsets.z, rect.height + outsets.y + outsets.w);
        }
        bool overlaps(const RectF& a, const RectF& b)
        {
            return a.offset_x < b.offset_x + b.width && b.offset_x < a.offset_x + a.width &&
                a.offset_y < b.offset_y + b.height && b.offset_y < a.offset_y + a.height;
        }
        bool finite_matrix(const Float4x4U& matrix)
        {
            const f32* values = (const f32*)&matrix;
            for(u32 i = 0; i < 16; ++i) if(!std::isfinite(values[i])) return false;
            return true;
        }
        u32 append_program(Vector<ProgramUpload>& uploads, u32& num_floats, Span<const f32> source)
        {
            for(const auto& upload : uploads)
                if(upload.data.data() == source.data() && upload.data.size() == source.size()) return upload.first_float;
            u32 page_offset = num_floats % SDF_PROGRAM_PAGE_FLOATS;
            if(page_offset && page_offset + source.size() > SDF_PROGRAM_PAGE_FLOATS)
                num_floats += SDF_PROGRAM_PAGE_FLOATS - page_offset;
            u32 first = num_floats;
            uploads.push_back({source, first});
            num_floats += (u32)source.size();
            return first;
        }
        RV validate_draw(const DrawDesc& draw)
        {
            if(!draw.shape.data.data() || !draw.paint.data.data() ||
                draw.shape.data.empty() || draw.paint.data.empty() ||
                draw.shape.data.size() > MAX_SHAPE_FLOATS || draw.paint.data.size() > MAX_COLOR_FLOATS ||
                !std::isfinite(draw.origin.x) || !std::isfinite(draw.origin.y)) return E_BAD_ARGUMENTS;
            if(draw.domain.mode != RasterDomainMode::automatic && draw.domain.mode != RasterDomainMode::explicit_rect)
                return E_BAD_ARGUMENTS;
            if(draw.domain.mode == RasterDomainMode::automatic && draw.paint.info.uses_raster_domain)
                return set_error(E_BAD_ARGUMENTS, "Unbounded SDF paint requires an explicit finite raster domain.");
            if(draw.domain.mode == RasterDomainMode::explicit_rect && !finite_rect(draw.domain.rect)) return E_BAD_ARGUMENTS;
            if(draw.clip.rect_enabled && !finite_rect(draw.clip.rect)) return E_BAD_ARGUMENTS;
            if(draw.clip.rounded_rect_enabled)
            {
                if(!finite_rect(draw.clip.rounded_rect)) return E_BAD_ARGUMENTS;
                const Float4U& r = draw.clip.rounded_radii;
                if(!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.z) || !std::isfinite(r.w) ||
                    r.x < 0.0f || r.y < 0.0f || r.z < 0.0f || r.w < 0.0f) return E_BAD_ARGUMENTS;
            }
            return ok;
        }
    }

    RV Renderer::init(RHI::IDevice* device)
    {
        using namespace RHI;
        lutry
        {
            m_device = device ? device : get_main_device();
            lucheck(m_device);
            DescriptorSetLayoutBinding bindings[] = {
                DescriptorSetLayoutBinding::uniform_buffer_view(0, 1, ShaderVisibilityFlag::all),
                DescriptorSetLayoutBinding::read_buffer_view(1, 1, ShaderVisibilityFlag::pixel),
                DescriptorSetLayoutBinding::read_buffer_view(2, 1, ShaderVisibilityFlag::pixel),
                DescriptorSetLayoutBinding::read_buffer_view(3, 1, ShaderVisibilityFlag::vertex)
            };
            luset(m_sdf_descriptor_set_layout,
                m_device->new_descriptor_set_layout(DescriptorSetLayoutDesc({bindings, 4})));
            IDescriptorSetLayout* descriptor_set_layout = m_sdf_descriptor_set_layout;
            luset(m_sdf_pipeline_layout, m_device->new_pipeline_layout(PipelineLayoutDesc(
                {&descriptor_set_layout, 1}, PipelineLayoutFlag::allow_input_assembler_input_layout)));

            Float2U vertices[] = {
                Float2U(0.0f, 0.0f), Float2U(0.0f, 1.0f),
                Float2U(1.0f, 1.0f), Float2U(1.0f, 0.0f)
            };
            u16 indices[] = {0, 1, 2, 0, 2, 3};
            luset(m_sdf_vertex_buffer, m_device->new_buffer(MemoryType::upload,
                BufferDesc(BufferUsageFlag::vertex_buffer, sizeof(vertices))));
            luset(m_sdf_index_buffer, m_device->new_buffer(MemoryType::upload,
                BufferDesc(BufferUsageFlag::index_buffer, sizeof(indices))));
            void* mapped_data = nullptr;
            luexp(m_sdf_vertex_buffer->map(0, 0, &mapped_data));
            memcpy(mapped_data, vertices, sizeof(vertices));
            m_sdf_vertex_buffer->unmap(0, sizeof(vertices));
            luexp(m_sdf_index_buffer->map(0, 0, &mapped_data));
            memcpy(mapped_data, indices, sizeof(indices));
            m_sdf_index_buffer->unmap(0, sizeof(indices));
        }
        lucatchret;
        return ok;
    }

    RV Renderer::create_sdf_pipeline(RHI::Format render_target_format, RHI::Format depth_stencil_format,
        const RendererPassDesc& surface)
    {
        using namespace RHI;
        lutry
        {
            GraphicsPipelineStateDesc desc;
            InputBindingDesc input_bindings[] = {
                InputBindingDesc(0, sizeof(Float2U), InputRate::per_vertex),
                InputBindingDesc(1, sizeof(SDFInstance), InputRate::per_instance)
            };
            InputAttributeDesc input_attributes[] = {
                InputAttributeDesc(0, 0, 0, Format::rg32_float),
                InputAttributeDesc(1, 1, offsetof(SDFInstance, draw_rect), Format::rgba32_float),
                InputAttributeDesc(2, 1, offsetof(SDFInstance, evaluation_origin), Format::rg32_float),
                InputAttributeDesc(3, 1, offsetof(SDFInstance, program_data), Format::rgba32_uint)
            };
            desc.input_layout = InputLayoutDesc({input_bindings, 2}, {input_attributes, 4});
            desc.pipeline_layout = m_sdf_pipeline_layout;
            desc.vs = LUNA_CPPSL_GET_SHADER_DATA(SDFVS);
            desc.ps = LUNA_CPPSL_GET_SHADER_DATA(SDFPS);
            desc.blend_state = BlendDesc({AttachmentBlendDesc(true,
                BlendFactor::one, BlendFactor::one_minus_src_alpha, BlendOp::add,
                BlendFactor::one, BlendFactor::one_minus_src_alpha, BlendOp::add,
                ColorWriteMask::all)});
            desc.rasterizer_state = RasterizerDesc(FillMode::solid, surface.cull_mode,
                false, false, false, false, false);
            desc.depth_stencil_state = DepthStencilDesc(surface.depth_test_enable,
                surface.depth_write_enable, surface.depth_compare_function);
            desc.num_color_attachments = 1;
            desc.color_formats[0] = render_target_format;
            desc.depth_stencil_format = depth_stencil_format;
            luset(m_sdf_pipeline_state, m_device->new_graphics_pipeline_state(desc));
        }
        lucatchret;
        return ok;
    }

    RV Renderer::prepare_sdf_resources()
    {
        using namespace RHI;
        if(m_sdf_instances.empty()) return ok;
        if(m_sdf_states.empty())
            return set_error(E_BAD_DATA, "SDF instances were compiled without raster states.");
        lutry
        {
            void* mapped_data = nullptr;
            if(m_sdf_instance_capacity < m_sdf_instances.size())
            {
                luset(m_sdf_instance_buffer, m_device->new_buffer(MemoryType::upload,
                    BufferDesc(BufferUsageFlag::vertex_buffer,
                        sizeof(SDFInstance) * m_sdf_instances.size())));
                m_sdf_instance_capacity = m_sdf_instances.size();
            }
            usize instance_bytes = sizeof(SDFInstance) * m_sdf_instances.size();
            luexp(m_sdf_instance_buffer->map(0, 0, &mapped_data));
            memcpy(mapped_data, m_sdf_instances.data(), instance_bytes);
            m_sdf_instance_buffer->unmap(0, instance_bytes);

            if(m_sdf_state_capacity < m_sdf_states.size())
            {
                luset(m_sdf_state_buffer, m_device->new_buffer(MemoryType::upload,
                    BufferDesc(BufferUsageFlag::read_buffer,
                        sizeof(SDFState) * m_sdf_states.size())));
                m_sdf_state_capacity = m_sdf_states.size();
            }
            usize state_bytes = sizeof(SDFState) * m_sdf_states.size();
            luexp(m_sdf_state_buffer->map(0, 0, &mapped_data));
            memcpy(mapped_data, m_sdf_states.data(), state_bytes);
            m_sdf_state_buffer->unmap(0, state_bytes);

            auto upload_pages = [&](const Vector<ProgramUpload>& uploads, u32 float_count, Vector<SDFProgramPage>& pages) -> RV
            {
                usize num_pages = ((usize)float_count + SDF_PROGRAM_PAGE_FLOATS - 1) /
                    SDF_PROGRAM_PAGE_FLOATS;
                pages.resize(num_pages);
                for(usize page_index = 0; page_index < num_pages; ++page_index)
                {
                    usize first_float = page_index * SDF_PROGRAM_PAGE_FLOATS;
                    u32 num_floats = (u32)min<usize>(SDF_PROGRAM_PAGE_FLOATS,
                        float_count - first_float);
                    usize num_bytes = (usize)num_floats * sizeof(f32);
                    SDFProgramPage& page = pages[page_index];
                    if(!page.buffer || page.buffer->get_desc().size < num_bytes)
                    {
                        auto buffer_result = m_device->new_buffer(MemoryType::upload,
                            BufferDesc(BufferUsageFlag::read_buffer, num_bytes));
                        if(failed(buffer_result)) return buffer_result.errcode();
                        page.buffer = buffer_result.get();
                    }
                    page.num_floats = num_floats;
                    void* page_data = nullptr;
                    RV map_result = page.buffer->map(0, 0, &page_data);
                    if(failed(map_result)) return map_result;
                    for(const auto& upload : uploads)
                    {
                        if(upload.first_float / SDF_PROGRAM_PAGE_FLOATS != page_index) continue;
                        memcpy((f32*)page_data + upload.first_float - first_float,
                            upload.data.data(), upload.data.size() * sizeof(f32));
                    }
                    page.buffer->unmap(0, num_bytes);
                }
                return ok;
            };
            luexp(upload_pages(m_shape_uploads, m_shape_float_count, m_sdf_shape_pages));
            luexp(upload_pages(m_paint_uploads, m_paint_float_count, m_sdf_color_pages));

            for(SDFPagePair& pair : m_sdf_page_pairs)
            {
                if(pair.shape_page >= m_sdf_shape_pages.size() ||
                    pair.color_page >= m_sdf_color_pages.size())
                {
                    return set_error(E_BAD_DATA, "SDF draw references an unavailable program page.");
                }
                lulet(descriptor_set, m_device->new_descriptor_set(
                    RHI::DescriptorSetDesc(m_sdf_descriptor_set_layout)));
                pair.descriptor_set = descriptor_set;
                SDFProgramPage& shape_page = m_sdf_shape_pages[pair.shape_page];
                SDFProgramPage& color_page = m_sdf_color_pages[pair.color_page];
                luexp(pair.descriptor_set->update_descriptors({
                    WriteDescriptorSet::uniform_buffer_view(0,
                        BufferViewDesc::uniform_buffer(m_frame_buffers[pair.range_index], 0,
                            (u32)m_frame_buffers[pair.range_index]->get_desc().size)),
                    WriteDescriptorSet::read_buffer_view(1,
                        BufferViewDesc::structured_buffer(shape_page.buffer, 0,
                            shape_page.num_floats, sizeof(f32))),
                    WriteDescriptorSet::read_buffer_view(2,
                        BufferViewDesc::structured_buffer(color_page.buffer, 0,
                            color_page.num_floats, sizeof(f32))),
                    WriteDescriptorSet::read_buffer_view(3,
                        BufferViewDesc::structured_buffer(m_sdf_state_buffer, 0,
                            (u32)m_sdf_states.size(), sizeof(SDFState)))
                }));
            }
        }
        lucatchret;
        return ok;
    }

    void Renderer::render_sdf(RHI::ICommandBuffer* cmdbuf, const RenderBatch& batch)
    {
        using namespace RHI;
        if(batch.resource_index >= m_sdf_page_pairs.size() || !batch.count) return;
        cmdbuf->set_graphics_pipeline_state(m_sdf_pipeline_state);
        cmdbuf->set_graphics_pipeline_layout(m_sdf_pipeline_layout);
        cmdbuf->set_viewport(m_pass.viewport);
        i32 left = (i32)std::floor(m_pass.viewport.top_left_x);
        i32 top = (i32)std::floor(m_pass.viewport.top_left_y);
        cmdbuf->set_scissor_rect(RectI(left, top,
            (i32)std::ceil((f64)m_pass.viewport.top_left_x + m_pass.viewport.width) - left,
            (i32)std::ceil((f64)m_pass.viewport.top_left_y + m_pass.viewport.height) - top));
        cmdbuf->set_graphics_descriptor_set(0,
            m_sdf_page_pairs[batch.resource_index].descriptor_set);
        VertexBufferView vertex_views[] = {
            VertexBufferView(m_sdf_vertex_buffer, 0, sizeof(Float2U) * 4, sizeof(Float2U)),
            VertexBufferView(m_sdf_instance_buffer, 0,
                sizeof(SDFInstance) * m_sdf_instances.size(), sizeof(SDFInstance))
        };
        cmdbuf->set_vertex_buffers(0, {vertex_views, 2});
        cmdbuf->set_index_buffer(IndexBufferView(m_sdf_index_buffer, 0,
            sizeof(u16) * 6, Format::r16_uint));
        cmdbuf->draw_indexed_instanced(6, batch.count, 0, 0, batch.first);
    }

    RV Renderer::begin(const RendererPassDesc& desc)
    {
        if(desc.sample_count != 1) return E_NOT_SUPPORTED;
        const auto& v = desc.viewport;
        if(desc.color_format == RHI::Format::unknown || !std::isfinite(v.top_left_x) || !std::isfinite(v.top_left_y) ||
            !std::isfinite(v.width) || !std::isfinite(v.height) || v.top_left_x < 0.0f || v.top_left_y < 0.0f ||
            v.width <= 0.0f || v.height <= 0.0f || (f64)v.top_left_x + v.width > I32_MAX ||
            (f64)v.top_left_y + v.height > I32_MAX || !std::isfinite(v.min_depth) || !std::isfinite(v.max_depth) ||
            v.min_depth < 0.0f || v.max_depth > 1.0f || v.min_depth > v.max_depth ||
            (desc.depth_write_enable && !desc.depth_test_enable) ||
            (desc.depth_test_enable && desc.depth_stencil_format == RHI::Format::unknown)) return E_BAD_ARGUMENTS;
        if(!m_sdf_pipeline_state || desc.color_format != m_pass.color_format ||
            desc.depth_stencil_format != m_pass.depth_stencil_format || desc.depth_test_enable != m_pass.depth_test_enable ||
            desc.depth_write_enable != m_pass.depth_write_enable || desc.depth_compare_function != m_pass.depth_compare_function ||
            desc.cull_mode != m_pass.cull_mode)
        {
            RV result = create_sdf_pipeline(desc.color_format, desc.depth_stencil_format, desc);
            if(failed(result)) return result;
        }
        m_pass = desc;
        ++m_generation;
        m_recording = true;
        m_ready = false;
        m_prepared_cmdbuf = nullptr;
        m_blocks.clear();
        m_render_batches.clear();
        m_sdf_instances.clear();
        m_sdf_states.clear();
        m_sdf_page_pairs.clear();
        m_shape_uploads.clear();
        m_paint_uploads.clear();
        m_shape_float_count = 0;
        m_paint_float_count = 0;
        m_counters = {};
        return ok;
    }

    R<RenderRange> Renderer::draw(Span<const DrawDesc> draws, const Float4x4U& transform, DrawOrdering ordering)
    {
        if(!m_recording) return E_BAD_CALLING_TIME;
        if(!finite_matrix(transform) || (ordering != DrawOrdering::preserve && ordering != DrawOrdering::independent))
            return E_BAD_ARGUMENTS;
        for(const DrawDesc& desc : draws)
        {
            RV validation = validate_draw(desc);
            if(failed(validation)) return validation.errcode();
        }
        if(m_blocks.size() >= U32_MAX) return E_OUT_OF_RANGE;
        RecordingBlock block;
        block.draws.insert(block.draws.end(), draws.begin(), draws.end());
        block.transform = transform;
        block.ordering = ordering;
        u32 index = (u32)m_blocks.size();
        m_blocks.push_back(move(block));
        return RenderRange {m_owner, m_generation, index};
    }

    RV Renderer::end()
    {
        if(!m_recording) return E_BAD_CALLING_TIME;
        m_recording = false;
        lutry
        {
            m_frame_buffers.resize(m_blocks.size());
            for(u32 block_index = 0; block_index < m_blocks.size(); ++block_index)
            {
                auto& block = m_blocks[block_index];
                struct Pending { SDFInstance instance; u32 pair; };
                Vector<Pending> pending;
                for(const DrawDesc& draw : block.draws)
                {
                    const ShapeProgram& shape = draw.shape.info;
                    const PaintProgram& paint = draw.paint.info;
                    RectF bounds = draw.domain.mode == RasterDomainMode::explicit_rect ? draw.domain.rect :
                        expand(shape.bounds, paint.effect_outsets);
                    bounds.offset_x += draw.origin.x;
                    bounds.offset_y += draw.origin.y;
                    if(!finite_rect(bounds)) return E_BAD_ARGUMENTS;
                    if(!visible(bounds) || (draw.clip.rect_enabled &&
                        (!visible(draw.clip.rect) || !overlaps(bounds, draw.clip.rect))) ||
                        (draw.clip.rounded_rect_enabled &&
                        (!visible(draw.clip.rounded_rect) || !overlaps(bounds, draw.clip.rounded_rect)))) continue;
                    auto shape_data = draw.shape.data;
                    auto paint_data = draw.paint.data;
                    if(m_shape_float_count > U32_MAX - SDF_PROGRAM_PAGE_FLOATS - shape_data.size() ||
                        m_paint_float_count > U32_MAX - SDF_PROGRAM_PAGE_FLOATS - paint_data.size()) return E_OUT_OF_RANGE;
                    u32 shape_first = append_program(m_shape_uploads, m_shape_float_count, shape_data);
                    u32 paint_first = append_program(m_paint_uploads, m_paint_float_count, paint_data);
                    u32 shape_page = shape_first / SDF_PROGRAM_PAGE_FLOATS;
                    u32 paint_page = paint_first / SDF_PROGRAM_PAGE_FLOATS;
                    u32 pair_index = U32_MAX;
                    for(u32 i = 0; i < m_sdf_page_pairs.size(); ++i)
                    {
                        const auto& pair = m_sdf_page_pairs[i];
                        if(pair.shape_page == shape_page && pair.color_page == paint_page && pair.range_index == block_index)
                        { pair_index = i; break; }
                    }
                    if(pair_index == U32_MAX)
                    {
                        pair_index = (u32)m_sdf_page_pairs.size();
                        SDFPagePair pair;
                        pair.shape_page = shape_page;
                        pair.color_page = paint_page;
                        pair.range_index = block_index;
                        m_sdf_page_pairs.push_back(move(pair));
                    }
                    SDFState state;
                    const auto& clip = draw.clip;
                    state.clip_rect = Float4U(clip.rect.offset_x, clip.rect.offset_y, clip.rect.width, clip.rect.height);
                    state.rounded_clip_rect = Float4U(clip.rounded_rect.offset_x, clip.rounded_rect.offset_y,
                        clip.rounded_rect.width, clip.rounded_rect.height);
                    state.rounded_clip_radii = clip.rounded_radii;
                    u32 state_index = U32_MAX;
                    for(u32 i = 0; i < m_sdf_states.size(); ++i)
                        if(!memcmp(&state, &m_sdf_states[i], sizeof(state))) { state_index = i; break; }
                    if(state_index == U32_MAX) { state_index = (u32)m_sdf_states.size(); m_sdf_states.push_back(state); }
                    SDFInstance instance;
                    instance.draw_rect = Float4U(bounds.offset_x, bounds.offset_y, bounds.width, bounds.height);
                    instance.evaluation_origin = draw.origin;
                    u32 flags = (clip.rect_enabled ? 1u : 0u) | (clip.rounded_rect_enabled ? 2u : 0u);
                    instance.program_data = UInt4U(shape_first % SDF_PROGRAM_PAGE_FLOATS,
                        paint_first % SDF_PROGRAM_PAGE_FLOATS, flags | ((u32)paint_data.size() << 2), state_index);
                    pending.push_back({instance, pair_index});
                }
                if(block.ordering == DrawOrdering::independent && pending.size() > 1)
                    std::stable_sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) { return a.pair < b.pair; });
                block.first_batch = (u32)m_render_batches.size();
                for(const auto& entry : pending)
                {
                    u32 instance_index = (u32)m_sdf_instances.size();
                    m_sdf_instances.push_back(entry.instance);
                    if(m_render_batches.size() > block.first_batch && m_render_batches.back().resource_index == entry.pair)
                        ++m_render_batches.back().count;
                    else m_render_batches.push_back({instance_index, 1, entry.pair});
                }
                block.num_batches = (u32)m_render_batches.size() - block.first_batch;
                if(!pending.empty())
                {
                    usize size = align_upper(sizeof(SDFFrameBuffer), m_device->check_feature(
                        RHI::DeviceFeature::uniform_buffer_data_alignment).uniform_buffer_data_alignment);
                    if(!m_frame_buffers[block_index])
                        luset(m_frame_buffers[block_index], m_device->new_buffer(RHI::MemoryType::upload,
                            RHI::BufferDesc(RHI::BufferUsageFlag::uniform_buffer, size)));
                    void* mapped = nullptr;
                    luexp(m_frame_buffers[block_index]->map(0, 0, &mapped));
                    SDFFrameBuffer params {block.transform};
                    memcpy(mapped, &params, sizeof(params));
                    m_frame_buffers[block_index]->unmap(0, sizeof(params));
                }
            }
            luexp(prepare_sdf_resources());
            m_counters.draw_call_count = (u32)m_render_batches.size();
            m_counters.instance_count = (u32)m_sdf_instances.size();
            m_counters.state_count = (u32)m_sdf_states.size();
            m_counters.shape_float_count = (u32)m_shape_float_count;
            m_counters.paint_float_count = (u32)m_paint_float_count;
            m_counters.program_page_count = (u32)(((usize)m_shape_float_count + SDF_PROGRAM_PAGE_FLOATS - 1) /
                SDF_PROGRAM_PAGE_FLOATS + ((usize)m_paint_float_count + SDF_PROGRAM_PAGE_FLOATS - 1) / SDF_PROGRAM_PAGE_FLOATS);
            for(u32 i = 0; i < m_sdf_page_pairs.size(); ++i)
            {
                bool found = false;
                for(u32 j = 0; j < i; ++j)
                    if(m_sdf_page_pairs[i].shape_page == m_sdf_page_pairs[j].shape_page &&
                        m_sdf_page_pairs[i].color_page == m_sdf_page_pairs[j].color_page) { found = true; break; }
                if(!found) ++m_counters.page_pair_count;
            }
            m_counters.instance_upload_bytes = m_sdf_instances.size() * sizeof(SDFInstance);
            m_counters.state_upload_bytes = m_sdf_states.size() * sizeof(SDFState);
            m_counters.upload_bytes = m_counters.instance_upload_bytes + m_counters.state_upload_bytes +
                ((usize)m_shape_float_count + m_paint_float_count) * sizeof(f32);
            for(auto& block : m_blocks) block.draws.clear();
            m_shape_uploads.clear();
            m_paint_uploads.clear();
            m_ready = true;
        }
        lucatchret;
        return ok;
    }

    RV Renderer::prepare(RHI::ICommandBuffer* cmdbuf)
    {
        if(!m_ready) return E_BAD_CALLING_TIME;
        if(!cmdbuf || cmdbuf->get_device() != m_device.get()) return E_BAD_ARGUMENTS;
        using namespace RHI;
        Vector<BufferBarrier> barriers;
        if(!m_sdf_instances.empty())
        {
            barriers.push_back(BufferBarrier(m_sdf_vertex_buffer, BufferStateFlag::automatic, BufferStateFlag::vertex_buffer));
            barriers.push_back(BufferBarrier(m_sdf_index_buffer, BufferStateFlag::automatic, BufferStateFlag::index_buffer));
            barriers.push_back(BufferBarrier(m_sdf_instance_buffer, BufferStateFlag::automatic, BufferStateFlag::vertex_buffer));
            barriers.push_back(BufferBarrier(m_sdf_state_buffer, BufferStateFlag::automatic, BufferStateFlag::shader_read_vs));
            for(const auto& page : m_sdf_shape_pages) barriers.push_back(BufferBarrier(page.buffer, BufferStateFlag::automatic, BufferStateFlag::shader_read_ps));
            for(const auto& page : m_sdf_color_pages) barriers.push_back(BufferBarrier(page.buffer, BufferStateFlag::automatic, BufferStateFlag::shader_read_ps));
            for(u32 i = 0; i < m_blocks.size(); ++i)
                if(m_blocks[i].num_batches) barriers.push_back(BufferBarrier(m_frame_buffers[i], BufferStateFlag::automatic, BufferStateFlag::uniform_buffer_vs));
            cmdbuf->resource_barrier(barriers.cspan(), {});
        }
        m_prepared_cmdbuf = cmdbuf;
        return ok;
    }

    RV Renderer::submit(RHI::ICommandBuffer* cmdbuf, RenderRange range)
    {
        if(!m_ready || !m_prepared_cmdbuf) return E_BAD_CALLING_TIME;
        if(!cmdbuf || cmdbuf != m_prepared_cmdbuf || range.owner != m_owner || range.generation != m_generation ||
            range.index >= m_blocks.size()) return E_BAD_ARGUMENTS;
        const auto& block = m_blocks[range.index];
        for(u32 i = 0; i < block.num_batches; ++i) render_sdf(cmdbuf, m_render_batches[block.first_batch + i]);
        return ok;
    }

    RV Renderer::submit_all(RHI::ICommandBuffer* cmdbuf)
    {
        if(!m_ready || !m_prepared_cmdbuf) return E_BAD_CALLING_TIME;
        if(!cmdbuf || cmdbuf != m_prepared_cmdbuf) return E_BAD_ARGUMENTS;
        for(const auto& batch : m_render_batches) render_sdf(cmdbuf, batch);
        return ok;
    }

    LUNA_SDF_API R<Ref<IRenderer>> new_renderer(RHI::IDevice* device)
    {
        Ref<Renderer> renderer = new_object<Renderer>();
        RV result = renderer->init(device);
        if(failed(result)) return result.errcode();
        return Ref<IRenderer>(renderer);
    }
}

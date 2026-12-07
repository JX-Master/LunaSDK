/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file Internal.hpp
* @author JXMaster
* @date 2026/12/7
*/
#pragma once
#include "../Renderer.hpp"
#include <Luna/RHI/RHI.hpp>
#include <Luna/Runtime/Atomic.hpp>
#include "Internal.generated.hpp"

namespace Luna::SDF
{
    u64 new_owner_id();
    constexpr u32 SDF_PROGRAM_PAGE_FLOATS = 4 * 1024 * 1024;

    struct SDFInstance
    {
        Float4U draw_rect;
        Float2U evaluation_origin;
        UInt4U program_data;
    };
    struct SDFState
    {
        Float4U clip_rect;
        Float4U rounded_clip_rect;
        Float4U rounded_clip_radii;
    };
    struct SDFProgramPage
    {
        Ref<RHI::IBuffer> buffer;
        u32 num_floats = 0;
    };
    struct SDFPagePair
    {
        u32 shape_page = 0;
        u32 color_page = 0;
        u32 range_index = 0;
        Ref<RHI::IDescriptorSet> descriptor_set;
    };
    struct RenderBatch
    {
        u32 first = 0;
        u32 count = 0;
        u32 resource_index = 0;
    };
    struct RecordingBlock
    {
        Vector<DrawDesc> draws;
        Float4x4U transform;
        DrawOrdering ordering = DrawOrdering::preserve;
        u32 first_batch = 0;
        u32 num_batches = 0;
    };
    struct ProgramUpload
    {
        Span<const f32> data;
        u32 first_float = 0;
    };
    struct [[Luna::struct("{4D51437F-D94D-467A-BAEB-504B15D736C5}")]] Renderer : IRenderer
    {
        luiimpl();
        u64 m_owner = new_owner_id();
        u64 m_generation = 0;
        bool m_recording = false;
        bool m_ready = false;
        RHI::ICommandBuffer* m_prepared_cmdbuf = nullptr;
        RendererPassDesc m_pass;
        Ref<RHI::IDevice> m_device;
        Ref<RHI::IDescriptorSetLayout> m_sdf_descriptor_set_layout;
        Ref<RHI::IPipelineLayout> m_sdf_pipeline_layout;
        Ref<RHI::IPipelineState> m_sdf_pipeline_state;
        Ref<RHI::IBuffer> m_sdf_vertex_buffer;
        Ref<RHI::IBuffer> m_sdf_index_buffer;
        Ref<RHI::IBuffer> m_sdf_instance_buffer;
        Ref<RHI::IBuffer> m_sdf_state_buffer;
        Vector<Ref<RHI::IBuffer>> m_frame_buffers;
        Vector<RecordingBlock> m_blocks;
        Vector<RenderBatch> m_render_batches;
        Vector<SDFInstance> m_sdf_instances;
        Vector<SDFState> m_sdf_states;
        Vector<ProgramUpload> m_shape_uploads;
        Vector<ProgramUpload> m_paint_uploads;
        u32 m_shape_float_count = 0;
        u32 m_paint_float_count = 0;
        Vector<SDFProgramPage> m_sdf_shape_pages;
        Vector<SDFProgramPage> m_sdf_color_pages;
        Vector<SDFPagePair> m_sdf_page_pairs;
        RendererPerformanceCounters m_counters;
        usize m_sdf_instance_capacity = 0;
        usize m_sdf_state_capacity = 0;
        RV init(RHI::IDevice* device);
        RV create_sdf_pipeline(RHI::Format color_format, RHI::Format depth_format, const RendererPassDesc& pass);
        RV prepare_sdf_resources();
        void render_sdf(RHI::ICommandBuffer* cmdbuf, const RenderBatch& batch);
        virtual RV begin(const RendererPassDesc& desc) override;
        virtual R<RenderRange> draw(Span<const DrawDesc> draws, const Float4x4U& transform, DrawOrdering ordering) override;
        virtual RV end() override;
        virtual RV prepare(RHI::ICommandBuffer* cmdbuf) override;
        virtual RV submit(RHI::ICommandBuffer* cmdbuf, RenderRange range) override;
        virtual RV submit_all(RHI::ICommandBuffer* cmdbuf) override;
        virtual RendererPerformanceCounters get_performance_counters() const override { return m_counters; }
    };
}

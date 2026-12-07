/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file Renderer.hpp
* @author JXMaster
* @date 2026/12/7
*/
#pragma once
#include "Program.hpp"
#include <Luna/RHI/CommandBuffer.hpp>
#include <Luna/RHI/PipelineState.hpp>
#include <Luna/Runtime/Math/Matrix.hpp>
#include "Renderer.generated.hpp"

namespace Luna::SDF
{
    //! Selects automatic effect bounds or an explicit finite program-local evaluation rectangle.
    enum class RasterDomainMode : u8
    {
        //! Derives the finite domain from the shape and bounded paint effects.
        automatic,
        //! Uses the exact finite program-local rectangle supplied by the caller.
        explicit_rect
    };
    //! Describes the finite domain in which a shape and paint are evaluated.
    struct RasterDomain
    {
        //! Automatic domains require every effect to have a finite derived bound.
        RasterDomainMode mode = RasterDomainMode::automatic;
        //! Final program-local domain when mode is explicit_rect; an empty rectangle draws nothing.
        RectF rect = RectF(0.0f, 0.0f, 0.0f, 0.0f);
    };
    //! Surface-space raster clips, independent of paint distance clipping.
    struct RasterClip
    {
        //! Enables rectangular clipping. An enabled empty rectangle rejects all fragments.
        bool rect_enabled = false;
        //! Surface-space rectangular clip.
        RectF rect = RectF(0.0f, 0.0f, 0.0f, 0.0f);
        //! Enables an additional antialiased rounded rectangular clip.
        bool rounded_rect_enabled = false;
        //! Surface-space rounded clip.
        RectF rounded_rect = RectF(0.0f, 0.0f, 0.0f, 0.0f);
        //! Top-left, top-right, bottom-right and bottom-left corner radii.
        Float4U rounded_radii = Float4U(0.0f);
    };
    //! One analytic draw embedding validated non-owning shape and paint views.
    struct DrawDesc
    {
        //! Reusable shape view. Only its referenced scalar data must remain unchanged until end completes.
        Shape shape;
        //! Ordered paint/effect program. The renderer trusts its data and metadata without revalidating instructions.
        Paint paint;
        //! Translation from program-local into surface coordinates.
        Float2U origin = Float2U(0.0f);
        //! Finite program-local raster domain.
        RasterDomain domain;
        //! Resolved surface-space raster clipping.
        RasterClip clip;
    };
    //! Permits batching only when explicitly authorized by the caller.
    enum class DrawOrdering : u8
    {
        //! Preserves submission order and merges only adjacent compatible draws.
        preserve,
        //! Allows compatible reordering inside this recording block.
        independent
    };
    //! Opaque renderer recording range; callers must not modify its token fields.
    struct RenderRange
    {
        //! Renderer owner identity.
        u64 owner = 0;
        //! Recording generation, invalidated by begin.
        u64 generation = 0;
        //! Private recording block index.
        u32 index = U32_MAX;
    };
    //! Compatibility of the caller-owned render pass. The initial renderer supports one single-sample color target.
    struct RendererPassDesc
    {
        //! Format of color attachment zero.
        RHI::Format color_format = RHI::Format::unknown;
        //! Depth-stencil format, or unknown when absent.
        RHI::Format depth_stencil_format = RHI::Format::unknown;
        //! Raster viewport used for every submitted range.
        RHI::Viewport viewport = RHI::Viewport(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
        //! Attachment sample count; values other than one are currently unsupported.
        u32 sample_count = 1;
        //! Enables scene depth testing.
        bool depth_test_enable = false;
        //! Enables depth writes; requires depth testing.
        bool depth_write_enable = false;
        //! Comparison used by scene depth testing.
        RHI::CompareFunction depth_compare_function = RHI::CompareFunction::less_equal;
        //! Triangle culling mode.
        RHI::CullMode cull_mode = RHI::CullMode::none;
    };
    //! Counters for the latest completed compilation; GPU memory layout remains private.
    struct RendererPerformanceCounters
    {
        //! Compiled instanced draw calls.
        u32 draw_call_count = 0;
        //! Visible quad instances.
        u32 instance_count = 0;
        //! Deduplicated raster states.
        u32 state_count = 0;
        //! Uploaded shape scalars, including page padding.
        u32 shape_float_count = 0;
        //! Uploaded paint scalars, including page padding.
        u32 paint_float_count = 0;
        //! Number of structured-buffer program pages.
        u32 program_page_count = 0;
        //! Distinct shape/paint page pairs, independent of projection bindings.
        u32 page_pair_count = 0;
        //! Uploaded instance bytes.
        usize instance_upload_bytes = 0;
        //! Uploaded raster-state bytes.
        usize state_upload_bytes = 0;
        //! Total instance, raster-state and scalar program upload bytes.
        usize upload_bytes = 0;
    };
    //! Compiles analytic draws and submits them inside caller-owned compatible graphics passes.
    struct [[Luna::interface("{10653976-1AC8-49AD-AC3E-00B9C0A4821C}")]] IRenderer : virtual Interface
    {
        //! Starts a recording and invalidates prior ranges. Previous GPU use must have finished.
        virtual RV begin(const RendererPassDesc& desc) = 0;
        //! Records a hard scheduling block and returns its opaque range.
        //! Copies descriptors, including their Shape/Paint views and metadata. Only scalar data is borrowed until end.
        //! Original descriptors and view objects may be changed or released after this call returns.
        //! Submitted programs must have valid matching metadata; instruction validation is the caller's responsibility.
        //! Projection maps surface coordinates (x,y,0,1) into clip space; no implicit Y conversion is applied.
        virtual R<RenderRange> draw(Span<const DrawDesc> draws, const Float4x4U& surface_to_clip,
            DrawOrdering ordering = DrawOrdering::preserve) = 0;
        //! Compiles and copies borrowed program spans directly into GPU upload pages. Sources may then be released.
        virtual RV end() = 0;
        //! Records SDF resource transitions outside any pass, after end and before submission.
        //! The caller transitions attachments; this method neither submits nor waits.
        virtual RV prepare(RHI::ICommandBuffer* cmdbuf) = 0;
        //! Submits one range inside a compatible pass after prepare. Does not begin or end that pass.
        virtual RV submit(RHI::ICommandBuffer* cmdbuf, RenderRange range) = 0;
        //! Submits the full recording in block order inside a compatible pass after prepare.
        virtual RV submit_all(RHI::ICommandBuffer* cmdbuf) = 0;
        //! Gets counters for the latest completed compilation.
        virtual RendererPerformanceCounters get_performance_counters() const = 0;
    };
    //! Creates a renderer on the given device, or the main RHI device when null.
    LUNA_SDF_API R<Ref<IRenderer>> new_renderer(RHI::IDevice* device = nullptr);
}

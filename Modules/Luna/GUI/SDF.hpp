/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file SDF.hpp
* @author JXMaster
* @date 2026/7/17
*/
#pragma once
#include "Base.hpp"
#include <Luna/SDF/Program.hpp>

namespace Luna
{
    namespace GUI
    {
        //! Legacy GUI names for the standalone SDF program API.
        //! Compatibility alias for @ref SDF::PaintProgram.
        using SDFColorProgram = SDF::PaintProgram;
        //! Compatibility alias for @ref SDF::ShapeProgram.
        using SDFShapeProgram = SDF::ShapeProgram;
        //! Compatibility alias for @ref SDF::GradientStop.
        using SDFGradientStop = SDF::GradientStop;
        //! Compatibility alias for @ref SDF::PaintInstruction.
        using SDFColorInstruction = SDF::PaintInstruction;
        //! Frame-local GUI program ranges; resolved into standalone SDF references during compilation.
        struct SDFDrawDesc
        {
            //! Shape metadata in the GUI frame scalar stream.
            SDF::ShapeProgram shape;
            //! Paint metadata in the GUI frame scalar stream.
            SDF::PaintProgram color;
        };
        //! Compatibility alias for @ref SDF::ShapeInstruction.
        using SDFShapeInstruction = SDF::ShapeInstruction;
        //! Compatibility alias for @ref SDF::DistanceClipDesc.
        using SDFClipDesc = SDF::DistanceClipDesc;
        //! Compatibility alias for @ref SDF::GradientSpread.
        using SDFGradientSpread = SDF::GradientSpread;
        //! Compatibility alias for @ref SDF::BufferRange.
        using SDFBufferRange = SDF::BufferRange;
        //! Compatibility alias for @ref SDF::DistanceClipMode.
        using SDFClipMode = SDF::DistanceClipMode;
        //! Compatibility name for @ref SDF::MAX_COLOR_INSTRUCTIONS.
        inline constexpr auto SDF_MAX_COLOR_INSTRUCTIONS = SDF::MAX_COLOR_INSTRUCTIONS;
        //! Compatibility name for @ref SDF::COLOR_INNER_CLIP_BIT.
        inline constexpr auto SDF_COLOR_INNER_CLIP_BIT = SDF::COLOR_INNER_CLIP_BIT;
        //! Compatibility name for @ref SDF::MAX_COLOR_STOPS.
        inline constexpr auto SDF_MAX_COLOR_STOPS = SDF::MAX_COLOR_STOPS;
        //! Compatibility name for @ref SDF::MAX_COLOR_FLOATS.
        inline constexpr auto SDF_MAX_COLOR_FLOATS = SDF::MAX_COLOR_FLOATS;
        //! Compatibility name for @ref SDF::COLOR_CLIP_MASK.
        inline constexpr auto SDF_COLOR_CLIP_MASK = SDF::COLOR_CLIP_MASK;
        //! Compatibility name for @ref SDF::MAX_SHAPE_INSTRUCTIONS.
        inline constexpr auto SDF_MAX_SHAPE_INSTRUCTIONS = SDF::MAX_SHAPE_INSTRUCTIONS;
        //! Compatibility name for @ref SDF::COLOR_OPCODE_MASK.
        inline constexpr auto SDF_COLOR_OPCODE_MASK = SDF::COLOR_OPCODE_MASK;
        //! Compatibility name for @ref SDF::MAX_SHAPE_STACK_DEPTH.
        inline constexpr auto SDF_MAX_SHAPE_STACK_DEPTH = SDF::MAX_SHAPE_STACK_DEPTH;
        //! Compatibility name for @ref SDF::COLOR_OUTER_CLIP_BIT.
        inline constexpr auto SDF_COLOR_OUTER_CLIP_BIT = SDF::COLOR_OUTER_CLIP_BIT;
        //! Compatibility name for @ref SDF::MAX_SHAPE_FLOATS.
        inline constexpr auto SDF_MAX_SHAPE_FLOATS = SDF::MAX_SHAPE_FLOATS;
        //! Appends one triangle primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] point0 First vertex in local logical coordinates.
        //! @param[in] point1 Second vertex in local logical coordinates.
        //! @param[in] point2 Third vertex in local logical coordinates.
        //! @remark Validation rejects non-finite coordinates and collinear or coincident vertices.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_triangle(Vector<f32>& floats, const Float2U& point0,
            const Float2U& point1, const Float2U& point2)
        {
            return SDF::shape_add_triangle(floats, point0, point1, point2);
        }
        //! Appends one prefix boolean operation to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] operation One of the four boolean operation instructions.
        //! @remark Append both child expressions immediately after this opcode. Shape programs use prefix order.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_operation(Vector<f32>& floats, SDFShapeInstruction operation)
        {
            return SDF::shape_add_operation(floats, operation);
        }
        //! Appends one rectangle primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] rect Primitive bounds in local logical coordinates.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_rectangle(Vector<f32>& floats, const RectF& rect)
        {
            return SDF::shape_add_rectangle(floats, rect);
        }
        //! Appends one rounded rectangle primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] rect Primitive bounds in local logical coordinates.
        //! @param[in] corner_radii Corner radii in top-left, top-right, bottom-right and bottom-left order.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_rounded_rectangle(Vector<f32>& floats, const RectF& rect,
            const Float4U& corner_radii)
        {
            return SDF::shape_add_rounded_rectangle(floats, rect, corner_radii);
        }
        //! Appends one circle primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] center Circle center in local logical coordinates.
        //! @param[in] radius Circle radius.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_circle(Vector<f32>& floats, const Float2U& center, f32 radius)
        {
            return SDF::shape_add_circle(floats, center, radius);
        }
        //! Appends one ellipse primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] center Ellipse center in local logical coordinates.
        //! @param[in] radii Horizontal and vertical radii.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_ellipse(Vector<f32>& floats, const Float2U& center,
            const Float2U& radii)
        {
            return SDF::shape_add_ellipse(floats, center, radii);
        }
        //! Appends one capsule primitive to an SDF shape program.
        //! @param[in,out] floats Destination shape floats.
        //! @param[in] point0 First center-line endpoint.
        //! @param[in] point1 Second center-line endpoint.
        //! @param[in] radius Capsule radius.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline void sdf_shape_add_capsule(Vector<f32>& floats, const Float2U& point0,
            const Float2U& point1, f32 radius)
        {
            return SDF::shape_add_capsule(floats, point0, point1, radius);
        }
        //! Appends one complete solid color instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] color Non-premultiplied sRGB color.
        //! @param[in] clip Signed-distance clip limits encoded with the instruction.
        //! @return Returns the appended float range, or an empty range for an invalid clip descriptor.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_solid(Vector<f32>& floats, const Float4U& color,
            const SDFClipDesc& clip = SDFClipDesc::fill())
        {
            return SDF::paint_add_solid(floats, color, clip);
        }
        //! Appends one complete linear gradient color instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] start Gradient line start in local logical coordinates.
        //! @param[in] end Gradient line end in local logical coordinates.
        //! @param[in] stops Sorted gradient stops.
        //! @param[in] spread Outside-interval spread behavior.
        //! @param[in] clip Signed-distance clip limits encoded with the instruction.
        //! @return Returns the appended float range, or an empty range for invalid parameters.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_linear_gradient(Vector<f32>& floats,
            const Float2U& start, const Float2U& end, Span<const SDFGradientStop> stops,
            SDFGradientSpread spread = SDFGradientSpread::pad,
            const SDFClipDesc& clip = SDFClipDesc::fill())
        {
            return SDF::paint_add_linear_gradient(floats, start, end, stops, spread, clip);
        }
        //! Appends one complete radial gradient color instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] center Gradient center in local logical coordinates.
        //! @param[in] radii Horizontal and vertical radii of the terminal ellipse.
        //! @param[in] stops Sorted gradient stops.
        //! @param[in] spread Outside-interval spread behavior.
        //! @param[in] clip Signed-distance clip limits encoded with the instruction.
        //! @return Returns the appended float range, or an empty range for invalid parameters.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_radial_gradient(Vector<f32>& floats,
            const Float2U& center, const Float2U& radii, Span<const SDFGradientStop> stops,
            SDFGradientSpread spread = SDFGradientSpread::pad,
            const SDFClipDesc& clip = SDFClipDesc::fill())
        {
            return SDF::paint_add_radial_gradient(floats, center, radii, stops, spread, clip);
        }
        //! Appends one complete conic gradient color instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] center Gradient center in local logical coordinates.
        //! @param[in] start_angle Clockwise start angle in radians from the positive X axis.
        //! @param[in] stops Sorted gradient stops.
        //! @param[in] spread Outside-interval spread behavior.
        //! @param[in] clip Signed-distance clip limits encoded with the instruction.
        //! @return Returns the appended float range, or an empty range for invalid parameters.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_conic_gradient(Vector<f32>& floats,
            const Float2U& center, f32 start_angle, Span<const SDFGradientStop> stops,
            SDFGradientSpread spread = SDFGradientSpread::pad,
            const SDFClipDesc& clip = SDFClipDesc::fill())
        {
            return SDF::paint_add_conic_gradient(floats, center, start_angle, stops, spread, clip);
        }
        //! Appends one complete four-corner bilinear gradient color instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] paint_rect Local-space rectangle used to normalize gradient coordinates.
        //! @param[in] top_left Top-left color in non-premultiplied sRGB space.
        //! @param[in] top_right Top-right color in non-premultiplied sRGB space.
        //! @param[in] bottom_right Bottom-right color in non-premultiplied sRGB space.
        //! @param[in] bottom_left Bottom-left color in non-premultiplied sRGB space.
        //! @param[in] clip Signed-distance clip limits encoded with the instruction.
        //! @return Returns the appended float range, or an empty range for an invalid clip descriptor.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_bilinear_gradient(Vector<f32>& floats,
            const RectF& paint_rect, const Float4U& top_left, const Float4U& top_right,
            const Float4U& bottom_right, const Float4U& bottom_left,
            const SDFClipDesc& clip = SDFClipDesc::fill())
        {
            return SDF::paint_add_bilinear_gradient(floats, paint_rect, top_left, top_right, bottom_right, bottom_left, clip);
        }
        //! Appends one complete unified shadow instruction.
        //! @param[in,out] floats Destination color floats.
        //! @param[in] color Shadow color in non-premultiplied sRGB space.
        //! @param[in] offset Shadow offset in local logical coordinates.
        //! @param[in] softness Standard deviation of the analytic shadow falloff.
        //! @param[in] spread Signed contour expansion before evaluating the shadow.
        //! @param[in] clip Signed-distance limits applied to the result. Inner-only zero draws an outer shadow;
        //! outer-only zero draws an inner shadow.
        //! @return Returns the appended float range, or an empty range for invalid parameters.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline SDFBufferRange sdf_color_add_shadow(Vector<f32>& floats,
            const Float4U& color, const Float2U& offset, f32 softness, f32 spread = 0.0f,
            const SDFClipDesc& clip = SDFClipDesc::inner(0.0f))
        {
            return SDF::paint_add_shadow(floats, color, offset, softness, spread, clip);
        }
        //! Validates one standalone SDF shape program.
        //! @param[in] floats Complete prefix shape expression.
        //! @param[out] out_program Receives derived range, bounds, instruction count, and stack depth when non-null.
        //! @return Returns success or a format error.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline RV validate_sdf_shape_program(Span<const f32> floats,
            SDFShapeProgram* out_program = nullptr)
        {
            return SDF::validate_shape_program(floats, out_program);
        }
        //! Validates one standalone SDF color program.
        //! @param[in] floats One or more complete consecutive color instructions.
        //! @param[out] out_program Receives the aggregate program metadata when non-null.
        //! @return Returns success or a format error.
        //! @remark A multi-instruction program applies all paints to the same shape in append order and
        //! composites each newer result over the accumulated result using premultiplied source-over blending.
        //! Non-shadow instructions without an outer clip are rejected in multi-instruction programs because
        //! their raster domain would otherwise be widened by the other effects.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline RV validate_sdf_color_program(Span<const f32> floats,
            SDFColorProgram* out_program = nullptr)
        {
            return SDF::validate_paint_program(floats, out_program);
        }
        //! Evaluates one standalone SDF shape program on the CPU.
        //! @param[in] floats Complete prefix shape expression.
        //! @param[in] point Local-space sample point.
        //! @return Returns a signed distance. Negative values are inside the shape.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline R<f32> evaluate_sdf_shape(Span<const f32> floats, const Float2U& point)
        {
            return SDF::evaluate_shape(floats, point);
        }
        //! Evaluates the ideal hard clip mask encoded in one SDF color instruction.
        //! @param[in] floats Exactly one complete color instruction.
        //! @param[in] distance Signed distance of the sample point from the source shape.
        //! @return Returns `1` when the point passes the clip limits, or `0` otherwise.
        //! @remark The renderer adds derivative-based anti-aliasing around enabled clip boundaries.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline R<f32> evaluate_sdf_clip(Span<const f32> floats, f32 distance)
        {
            return SDF::evaluate_clip(floats, distance);
        }
        //! Evaluates the base color of one standalone SDF color instruction on the CPU.
        //! @param[in] floats Exactly one complete color instruction.
        //! @param[in] point Local-space sample point.
        //! @return Returns a non-premultiplied sRGB color. For a shadow instruction this returns the shadow color;
        //! shape-dependent shadow coverage is evaluated by the renderer.
        //! @remark Compatibility wrapper around the standalone SDF program API.
        inline R<Float4U> evaluate_sdf_color(Span<const f32> floats,
            const Float2U& point)
        {
            return SDF::evaluate_paint(floats, point);
        }
    }
}

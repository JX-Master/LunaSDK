/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file Main.cpp
* @author JXMaster
* @date 2026/12/7
*/
#include <Luna/SDF/Renderer.hpp>
#include <Luna/RHI/RHI.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Math/Transform.hpp>
#include <Luna/Test/Main.hpp>
#include <cstdio>
#include <limits>

using namespace Luna;

namespace
{
    RV test_programs()
    {
        lutry
        {
            Vector<f32> floats;
            SDF::shape_add_operation(floats, SDF::ShapeInstruction::difference_op);
            SDF::shape_add_rectangle(floats, RectF(0.0f, 0.0f, 20.0f, 20.0f));
            SDF::shape_add_circle(floats, Float2U(10.0f), 4.0f);
            lulet(shape, SDF::validate_shape(floats.cspan()));
            luassert_always(shape.data.data() == floats.data() && shape.data.size() == floats.size());
            luassert_always(shape.info.num_instructions == 3);
            lulet(center, SDF::evaluate_shape(shape.data, Float2U(10.0f)));
            lulet(inside, SDF::evaluate_shape(shape.data, Float2U(2.0f)));
            luassert_always(center > 0.0f && inside < 0.0f);
            luassert_always(failed(SDF::validate_shape({floats.data(), floats.size() - 1})));
            floats.clear();
            SDF::paint_add_solid(floats, Float4U(1.0f, 0.0f, 0.0f, 1.0f), SDF::DistanceClipDesc::stroke(4.0f));
            lulet(paint, SDF::validate_paint(floats.cspan()));
            luassert_always(paint.data.data() == floats.data() && paint.info.num_instructions == 1);
            lulet(mask, SDF::evaluate_clip(paint.data, 1.0f));
            lulet(outside, SDF::evaluate_clip(paint.data, 3.0f));
            luassert_always(mask == 1.0f && outside == 0.0f);
            SDF::GradientStop stops[] = {{0.0f, Float4U(1.0f, 0.0f, 0.0f, 1.0f)},
                {1.0f, Float4U(0.0f, 0.0f, 1.0f, 1.0f)}};
            floats.clear();
            SDF::paint_add_linear_gradient(floats, Float2U(0.0f), Float2U(10.0f, 0.0f), {stops, 2});
            lulet(color, SDF::evaluate_paint(floats.cspan(), Float2U(5.0f, 0.0f)));
            luassert_always(abs(color.x - 0.5f) < 0.001f && abs(color.z - 0.5f) < 0.001f);
            floats[0] = std::numeric_limits<f32>::quiet_NaN();
            luassert_always(failed(SDF::validate_paint_program(floats.cspan())));
        }
        lucatchret;
        return ok;
    }

    void expect_pixel(const u8* data, u64 pitch, u32 x, u32 y, i32 red, i32 green, i32 blue)
    {
        const u8* pixel = data + y * pitch + x * 4;
        luassert_always(abs((i32)pixel[0] - red) <= 2 && abs((i32)pixel[1] - green) <= 2 &&
            abs((i32)pixel[2] - blue) <= 2 && pixel[3] == 255);
    }

    RV test_rendering()
    {
        using namespace RHI;
        lutry
        {
            auto device = get_main_device();
            u32 queue = U32_MAX;
            for(u32 i = 0; i < device->get_num_command_queues(); ++i)
                if(device->get_command_queue_desc(i).type == CommandQueueType::graphics) { queue = i; break; }
            if(queue == U32_MAX) return E_NOT_SUPPORTED;
            lulet(cmdbuf, device->new_command_buffer(queue));
            lulet(texture, device->new_texture(MemoryType::local, TextureDesc::tex2d(Format::rgba8_unorm,
                TextureUsageFlag::color_attachment | TextureUsageFlag::copy_source, 64, 64, 1, 1)));
            lulet(renderer, SDF::new_renderer(device));
            SDF::RendererPassDesc pass;
            pass.color_format = Format::rgba8_unorm;
            pass.viewport = Viewport(0.0f, 0.0f, 64.0f, 64.0f, 0.0f, 1.0f);
            auto unsupported = pass;
            unsupported.sample_count = 4;
            luassert_always(failed(renderer->begin(unsupported)));
            // Caller-owned arrays require no program repository or Vector-based source storage.
            f32 square_floats[] = {(f32)(u32)SDF::ShapeInstruction::rectangle, 0.0f, 0.0f, 32.0f, 32.0f};
            f32 circle_floats[] = {(f32)(u32)SDF::ShapeInstruction::circle, 16.0f, 16.0f, 10.0f};
            constexpr f32 solid_fill = (f32)((u32)SDF::PaintInstruction::solid | SDF::COLOR_OUTER_CLIP_BIT);
            f32 red_green_floats[] = {solid_fill, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
                solid_fill, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f};
            f32 blue_floats[] = {solid_fill, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
            const f32 unbounded_floats[] = {(f32)(u32)SDF::PaintInstruction::solid, 1.0f, 1.0f, 1.0f, 1.0f};
            lulet(square, SDF::validate_shape({square_floats, 5}));
            lulet(circle, SDF::validate_shape({circle_floats, 4}));
            // Two valid paint spans share a base pointer but have different lengths.
            lulet(red, SDF::validate_paint({red_green_floats, 6}));
            lulet(green, SDF::validate_paint({red_green_floats, 12}));
            lulet(blue, SDF::validate_paint({blue_floats, 6}));
            lulet(unbounded, SDF::validate_paint({unbounded_floats, 5}));
            SDF::DrawDesc draw;
            draw.shape = square;
            draw.paint = red;
            Float4x4U projection = ProjectionMatrix::make_orthographic_off_center(0.0f, 64.0f, 64.0f, 0.0f, 0.0f, 1.0f);
            luassert_always(failed(renderer->draw({&draw, 1}, projection)));
            luexp(renderer->begin(pass));
            auto invalid = draw;
            invalid.paint = unbounded;
            luassert_always(failed(renderer->draw({&invalid, 1}, projection)));
            invalid.domain = {SDF::RasterDomainMode::explicit_rect, RectF(0.0f, 0.0f, 4.0f, 4.0f)};
            invalid.clip.rect_enabled = true;
            lulet(empty_range, renderer->draw({&invalid, 1}, projection));
            lulet(red_range, renderer->draw({&draw, 1}, projection));
            draw.paint = green;
            draw.origin = Float2U(16.0f);
            draw.clip.rect_enabled = true;
            draw.clip.rect = RectF(16.0f, 16.0f, 16.0f, 16.0f);
            lulet(green_range, renderer->draw({&draw, 1}, projection));
            draw.shape = circle;
            draw.paint = blue;
            draw.origin = Float2U(0.0f);
            draw.clip.rect_enabled = false;
            Float4x4U translated = mul(AffineMatrix::make_translation(Float3(32.0f, 0.0f, 0.0f)), projection.to_float4x4());
            lulet(blue_range, renderer->draw({&draw, 1}, translated, SDF::DrawOrdering::independent));
            // Recording owns value copies of the views and descriptor, so these objects may be reset before end.
            square = {};
            circle = {};
            red = {};
            green = {};
            blue = {};
            draw = {};
            invalid = {};
            luexp(renderer->end());
            // After end, the GPU snapshot must also survive changing the borrowed scalar arrays.
            for(f32& value : square_floats) value = 0.0f;
            for(f32& value : circle_floats) value = 0.0f;
            for(f32& value : red_green_floats) value = 0.0f;
            for(f32& value : blue_floats) value = 0.0f;
            auto counters = renderer->get_performance_counters();
            luassert_always(counters.instance_count == 3 && counters.draw_call_count == 3);
            // Repeated uses of the square must share one uploaded shape program.
            luassert_always(counters.shape_float_count == 9);
            luassert_always(counters.paint_float_count == 24);
            luassert_always(failed(renderer->submit(cmdbuf, red_range)));
            luexp(renderer->prepare(cmdbuf));
            auto foreign = red_range;
            foreign.owner = 0;
            luassert_always(failed(renderer->submit(cmdbuf, foreign)));
            cmdbuf->resource_barrier({}, {TextureBarrier(texture, TEXTURE_BARRIER_ALL_SUBRESOURCES,
                TextureStateFlag::automatic, TextureStateFlag::color_attachment_write)});
            RenderPassDesc render_pass;
            render_pass.color_attachments[0] = ColorAttachment(texture, LoadOp::clear, StoreOp::store, Float4U(0.0f, 0.0f, 0.0f, 1.0f));
            cmdbuf->begin_render_pass(render_pass);
            luexp(renderer->submit(cmdbuf, red_range));
            luexp(renderer->submit(cmdbuf, green_range));
            luexp(renderer->submit(cmdbuf, blue_range));
            luexp(renderer->submit(cmdbuf, empty_range));
            cmdbuf->end_render_pass();
            u64 size = 0, pitch = 0, slice_pitch = 0;
            device->get_texture_data_placement_info(64, 64, 1, Format::rgba8_unorm, &size, nullptr, &pitch, &slice_pitch);
            lulet(readback, device->new_buffer(MemoryType::readback, BufferDesc(BufferUsageFlag::copy_dest, size)));
            cmdbuf->resource_barrier({BufferBarrier(readback, BufferStateFlag::automatic, BufferStateFlag::copy_dest)},
                {TextureBarrier(texture, TEXTURE_BARRIER_ALL_SUBRESOURCES, TextureStateFlag::automatic, TextureStateFlag::copy_source)});
            cmdbuf->begin_copy_pass();
            cmdbuf->copy_texture_to_buffer(readback, 0, (u32)pitch, (u32)slice_pitch, texture, {0, 0}, 0, 0, 0, 64, 64, 1);
            cmdbuf->end_copy_pass();
            luexp(cmdbuf->submit({}, {}, true));
            cmdbuf->wait();
            void* pixels = nullptr;
            luexp(readback->map(0, size, &pixels));
            expect_pixel((const u8*)pixels, pitch, 8, 8, 255, 0, 0);
            expect_pixel((const u8*)pixels, pitch, 24, 24, 128, 128, 0);
            expect_pixel((const u8*)pixels, pitch, 48, 16, 0, 0, 255);
            expect_pixel((const u8*)pixels, pitch, 2, 60, 0, 0, 0);
            readback->unmap(0, 0);
            luexp(cmdbuf->reset());
            luexp(renderer->begin(pass));
            luexp(renderer->end());
            luexp(renderer->prepare(cmdbuf));
            luassert_always(failed(renderer->submit(cmdbuf, red_range)));
            luexp(renderer->submit_all(cmdbuf));
            luexp(cmdbuf->submit({}, {}, true));
            cmdbuf->wait();
        }
        lucatchret;
        return ok;
    }
}

namespace
{
    Module* const g_sdf_modules[] = { SDF::module_sdf() };

    Test::RunConfig make_sdf_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "SDFTest";
        config.modules = { g_sdf_modules, sizeof(g_sdf_modules) / sizeof(g_sdf_modules[0]) };
        return config;
    }
}

LUNA_TEST(SDF, Programs) { luexpect_ok(test_programs()); }
LUNA_TEST(SDF, Rendering) { luexpect_ok(test_rendering()); }

LUNA_TEST_MAIN_WITH_CONFIG(make_sdf_run_config())

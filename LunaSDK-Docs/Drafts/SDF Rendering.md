# SDF Rendering

## Designed functionality
The renderer compiles analytic shapes into instanced quad draws and submits them inside an application-owned RHI graphics pass. It supports ordered interleaving with other renderers and projection into screen or world space.

## Concepts
`DrawDesc` embeds already validated Shape and Paint views by value. Their spans still borrow caller-owned scalar data. Its origin translates program-local coordinates into surface coordinates. An automatic raster domain derives a finite quad from bounded shape effects. An explicit program-local domain is the final finite evaluation region and may deliberately truncate effects. Paints without a finite outer bound require an explicit domain. An empty explicit domain draws nothing.

Raster clipping uses explicitly enabled rectangular and rounded rectangles in surface coordinates. An enabled empty clip draws nothing; disabling clipping is a separate operation. Distance clipping belongs to the paint program and is independent of raster clipping.

`RendererPassDesc` declares attachment formats, viewport and depth/culling compatibility. `RenderRange` is an opaque token for a recording block; it may cover several GPU batches. Preserved ordering is the default. Independent ordering explicitly permits reordering within one block and must only be used when composition permits it.

## Programming guide
1. Create a renderer for the intended RHI device and validate the caller-owned shape and paint data.
2. Call `begin` with pass compatibility data after previous GPU use has completed.
3. Call `draw` with draw descriptors and a surface-to-clip matrix. Save returned ranges for interleaving.
4. Keep the referenced scalar data unchanged until `end` completes. Original Shape/Paint objects and descriptors may be changed or released as soon as draw returns. End uploads each unique source span directly into mapped GPU pages; the caller may then release or change the CPU sources.
5. Call `prepare` outside any pass to prepare SDF resources. Transition color and depth attachments yourself.
6. Begin a compatible graphics pass and call `submit` for selected ranges, or `submit_all` for the complete recording.
7. End the pass, submit the command buffer and synchronize through RHI.

The renderer copies draw descriptors, including their Shape/Paint views and metadata, when recording. Only the scalar data referenced by the embedded spans remains borrowed. It trusts prior program validation. Pointer-and-length identity deduplicates repeated sources within one recording. GPU paging does not use intermediate scalar vectors.

The renderer does not begin passes, transition attachments, submit command buffers or wait for completion. A new begin invalidates previous ranges. Multiple frames in flight require separate externally synchronized renderer slots. Output is premultiplied RGBA with source-over blending. The initial backend supports one single-sample color attachment.

Renderer counters report instance/state counts, uploaded scalar programs, pages, draw calls and upload bytes. GPU layouts and page size remain private.

## Examples
The following continues the circle program example. The caller has created `color_texture` and a recording graphics `cmdbuf` and has initialized the SDF module.

```cpp
lulet(renderer, SDF::new_renderer());
SDF::RendererPassDesc pass;
pass.color_format = color_texture->get_desc().format;
pass.viewport = RHI::Viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
luexp(renderer->begin(pass));
Float4x4U projection = ProjectionMatrix::make_orthographic_off_center(
    0.0f, 640.0f, 480.0f, 0.0f, 0.0f, 1.0f);
lulet(range, renderer->draw({&circle, 1}, projection));
luexp(renderer->end());
luexp(renderer->prepare(cmdbuf));
cmdbuf->resource_barrier({}, {RHI::TextureBarrier(color_texture,
    RHI::TEXTURE_BARRIER_ALL_SUBRESOURCES, RHI::TextureStateFlag::automatic,
    RHI::TextureStateFlag::color_attachment_write)});
RHI::RenderPassDesc render_pass;
render_pass.color_attachments[0] = RHI::ColorAttachment(color_texture,
    RHI::LoadOp::clear, RHI::StoreOp::store, Float4U(0.0f));
cmdbuf->begin_render_pass(render_pass);
luexp(renderer->submit(cmdbuf, range));
cmdbuf->end_render_pass();
```

The caller transitions the texture to its next usage, submits and waits before reusing this renderer. Include `<Luna/Runtime/Math/Transform.hpp>` for the projection helper. `Tests/SDFTest` exercises non-owning validation, fixed-array source storage and offscreen pixel readback without a GUI or VG dependency.

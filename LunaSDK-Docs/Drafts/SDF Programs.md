# SDF Programs

## Designed functionality
Programs describe reusable analytic geometry and paint without GUI contexts or mandatory storage objects. CPU validation checks instructions and derives bounds and interpreter metadata without copying the scalar data.

## Concepts
A shape program contains one complete prefix expression of rectangles, four-corner rounded rectangles, circles, ellipses, capsules, triangles and boolean operations. Negative distance is inside the shape. A paint program contains ordered solid, linear, radial, conic, bilinear or analytic shadow instructions. Distance clipping implements fills, strokes and inner or outer effects. Paints compose with premultiplied source-over in the caller's numeric working space.

`Shape` and `Paint` are ordinary non-owning views. Each contains a `Span<const f32>` over caller-owned data and matching derived metadata. `validate_shape` and `validate_paint` return these views without allocating or copying scalar storage. The lower-level `validate_shape_program` and `validate_paint_program` APIs remain available when only metadata is required.

The caller chooses storage: fixed arrays, asset memory, arenas, vectors or other contiguous allocations. A view does not keep its source alive. The raw scalar format is a runtime representation, not a versioned file format.

## Programming guide
After Runtime initialization, construct scalars and validate each new or changed program. Store the returned Shape/Paint directly in `DrawDesc`. Both members are non-owning values; recording copies their spans and metadata without copying scalar data. Original descriptors and view objects may be reused or released after `draw` returns. Only the referenced scalar storage must remain alive and unchanged until the renderer completes `end`.

Rendering trusts previously validated programs and does not validate instructions again. Metadata must correspond to the exact submitted span. Revalidate whenever scalars change, including changes that affect bounds, instruction count or shadow outsets. Caller-defined generators may construct equivalent validated views directly when they guarantee the same contract.

Scalar builders that append to `Vector<f32>` are optional conveniences. A vector backing a submitted view must not grow, reallocate or change before end. CPU evaluation APIs support diagnostics and geometry queries; derivative antialiasing and shape-dependent shadow coverage are evaluated by the GPU renderer.

Original view objects may be reused or released after draw returns. Scalar storage may be reused or released after end. GPU recording resources have a separate lifetime and must remain valid until GPU completion.

## Examples
This example submits fixed arrays without a Vector or program repository:

```cpp
const f32 shape_floats[] = {
    (f32)(u32)SDF::ShapeInstruction::circle, 32.0f, 32.0f, 24.0f
};
const f32 paint_floats[] = {
    (f32)((u32)SDF::PaintInstruction::solid | SDF::COLOR_OUTER_CLIP_BIT),
    0.0f, 0.2f, 0.5f, 0.9f, 1.0f
};
lulet(shape, SDF::validate_shape({shape_floats, 4}));
lulet(paint, SDF::validate_paint({paint_floats, 6}));
SDF::DrawDesc circle;
circle.shape = shape;
circle.paint = paint;
circle.origin = Float2U(100.0f, 50.0f);
```

The shape view can be copied into several draws with different paints; all copies share the same scalar data. `ShapeProgram::bounds` and `PaintProgram::effect_outsets` expose the metadata used for automatic domains. Scalar arrays may reside in an application-owned asset or arena; view objects have no address-stability requirement.

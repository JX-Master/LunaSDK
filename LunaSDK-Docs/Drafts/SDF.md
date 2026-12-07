# SDF

## Designed functionality
The SDF module builds and renders analytic two-dimensional signed-distance shapes, CSG expressions, gradients, strokes and soft shape shadows. Shapes may be projected onto a scene plane without an intermediate texture. Its only module dependencies are Runtime and RHI.

## Concepts
Shape programs define signed distance; paint programs define ordered effects. Callers own scalar data; Shape and Paint views reference it without copying. Renderer recordings compile draws into private GPU resources and submit selected ranges into caller-owned graphics passes.

## Programming guide
Initialize `SDF::module_sdf()` through the Runtime module system. Use [[SDF Programs]] to create reusable programs and [[SDF Rendering]] to record rendering. See [[SDF GUI Integration]] for the GUI composition boundary.

Keep borrowed scalar storage valid and unchanged through renderer end, then release or reuse it. DrawDesc embeds Shape/Paint views, and draw records value copies, so original descriptors and view objects can be reused immediately after recording. Wait for GPU completion before destroying or reusing a renderer recording.

## Examples
```cpp
lupanic_if_failed(Luna::init());
{
    lupanic_if_failed(add_modules({SDF::module_sdf()}));
    lupanic_if_failed(init_modules());
    // Create programs and a renderer, record work, submit and wait through RHI.
    // Release application-owned renderers and resources before closing Runtime.
}
Luna::close();
```

Include `<Luna/Runtime/Runtime.hpp>` and the module foundation header `<Luna/SDF/SDF.hpp>` for initialization. Include `<Luna/SDF/Renderer.hpp>` for draw descriptors and rendering. Pure scalar construction, validation and CPU evaluation are available through `<Luna/SDF/Program.hpp>`, which only includes Runtime headers.

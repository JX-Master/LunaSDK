# SDF GUI Integration

## Designed functionality
GUI uses SDF for analytic geometry and shape effects while retaining complete control over its frame and render plan. Applications can use the same SDF module directly without creating a GUI context.

## Concepts
GUI owns element-relative coordinate resolution, style values, layer ordering, clipping policy and Paint Order. SDF receives validated non-owning program views and resolved surface coordinates. GUI convenience APIs retain frame-owned program storage and delayed draw-command generation.

GUI resolves each SDF command into a generic draw descriptor. Existing frame scalar storage is borrowed directly; generated temporary scalar programs use a Runtime stack allocation scope that lasts through renderer end. Shape/Paint views are stored directly in draw descriptors and value caches. It records ranges in painter order and submits them between VG batches and backdrop capture boundaries. Analytic shape shadows use SDF; background capture and filtering remain GUI composition operations.

## Programming guide
Existing GUI frame construction, layout, input routing and rendering order remain valid. GUI registers SDF as a module dependency and creates its own SDF renderer. The host continues to provide final attachments and a recording command buffer to GUI.

Custom non-GUI callers initialize SDF directly and follow [[SDF Programs]] and [[SDF Rendering]]. GUI stable IDs, layers and Paint Order IDs are not part of the SDF public interface.

## Examples
Run `dotnet run --project LunaBuild.csproj -- run --target SDFTest` for standalone non-owning CPU program and pixel-readback tests. Run `dotnet run --project LunaBuild.csproj -- run --target GUITest -- --headless --frames=2` to render every GUI sample slice twice without a window or swapchain. The latter includes mixed SDF/VG drawing, background filter planning and nested captures, and a projected surface with scene depth.

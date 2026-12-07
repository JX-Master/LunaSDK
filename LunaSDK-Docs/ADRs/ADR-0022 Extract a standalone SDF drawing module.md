## Status
Approved.

## Last updated
2026/12/7

## Background
GUI currently owns reusable analytic shape and paint programs, CPU validation and evaluation, and an RHI raster backend. Other renderers cannot use these capabilities without depending on GUI. GUI also mixes program paging, instance encoding and pipeline setup with painter-order compilation and backdrop composition.

## Decision
Introduce `Luna::SDF`, depending only on Runtime and RHI. This decision supersedes the GUI-owned SDF backend and private transient program ownership portions of [[ADR-0004 Introduce GUI foundation layer]]. GUI remains the owner of its element tree, coordinate resolution, layout clipping policy, Paint Order, VG integration, backdrop captures and render-pass scheduling.

The module provides:

1. CPU-only shape and paint instruction construction, validation, metadata and reference evaluation. Keep the existing scalar instruction semantics and bounded interpreter. Shape and paint programs remain separate so geometry can be reused with different effects.
2. Non-owning `Shape` and `Paint` views over caller-owned scalar data and derived validation metadata. Validation APIs return these views without copying or allocating scalar storage. Callers choose arrays, arenas, vectors, asset memory or other stable contiguous storage. There is no mandatory program-buffer object, handle registry or module-owned CPU program repository.
3. `DrawDesc`, separating program references, translation into surface coordinates, finite raster domain and rectangular/rounded raster clipping. Automatic domains are derived from bounded effects; unbounded paint requires an explicit finite domain. Explicit domains are program-local; raster clips are surface-local.
4. An RHI `IRenderer` with `begin`, `draw`, `end`, `prepare`, `submit` and `submit_all`. A draw recording returns an opaque renderer-owned range that remains valid until the next begin. End compiles immutable rendering data. Prepare runs outside a pass; submit runs inside a caller-owned compatible graphics pass. SDF never submits or waits on command buffers and never transitions the caller's attachments.
5. Preserved ordering by default. Explicit independent ranges permit compatible backend reordering within that range. Ranges are hard scheduling boundaries and may compile to several GPU draw calls.
6. Per-range surface-to-clip projection, optional scene depth testing and culling, premultiplied source-over output, and renderer counters. Colors are numeric non-premultiplied RGBA in the caller's working space; SDF performs no transfer-function conversion.

GPU program pages, descriptor pairs, instance encoding and raster-state deduplication are private. Program source is not a persistent serialized ABI. The initial renderer supports single-sample color targets, matching the extracted implementation.

GUI consumes SDF program utilities and the renderer. Existing GUI program construction entry points remain convenience APIs for frame-owned programs. Their legacy range metadata is resolved into SDF program references by the GUI compiler, preserving delayed generation and source compatibility for existing callers. GUI does not retain GPU SDF buffers, shaders or pipeline code. Background blur remains in GUI; analytic shape shadows move to SDF.

Draw descriptors embed Shape and Paint views by value. Recording copies these views and their derived metadata, so callers do not need stable view-object addresses and may reuse or release the original descriptors and view objects after draw returns. Only the referenced scalar data must remain alive and unchanged until end returns. The renderer trusts prior validation and does not parse programs again. Pointer-and-length identity deduplicates unchanged source spans within one recording. The compiler plans GPU page allocations and copies each unique scalar span directly into mapped upload pages, without intermediate scalar vectors. End snapshots data into renderer-owned GPU resources; sources may then be changed or released. The application must finish previous GPU use before reusing a renderer recording; multiple frames in flight use separate renderer instances or equivalent externally synchronized slots.

## Impact
SDF becomes usable without GUI, VG, Font or window-facing APIs. RHI retains its existing transitive platform dependencies. GUI retains existing drawing behavior and composition order. GPU implementation details can evolve without changing GUI command formats. Static arrays and dynamically generated paints share the same interface.

Finite-domain rules and explicit recording-range ownership add checks at module boundaries. Callers are responsible for program validity, metadata consistency and borrowed-memory lifetime; changes to scalar data require validation again before submission. CPU programs and GPU recording resources have distinct lifetimes. The first version retains upload-buffer allocation and bounded paging rather than introducing a separate persistent GPU asset cache.

## Alternatives considered
### Require an owning ProgramBuffer object
Rejected after interface review: mandatory storage ownership duplicates application containers, adds handle bookkeeping and scalar copies, and restricts static arrays and arena-backed data. Caller-owned validated views provide the required rendering information directly.

### Move only CPU helpers
Rejected: other modules would still need to implement the analytic renderer and its resource handling.

### Let SDF own render passes and final targets
Rejected: GUI must interleave SDF, VG and backdrop work in painter order, and scene renderers need to place SDF inside their own passes.

### Expose GPU instance layouts and page pairs
Rejected: callers would depend on packing and allocation details. Opaque recording ranges provide the required interleaving boundary.

### Move GUI Paint Order and background composition into SDF
Rejected: these policies belong to the composition layer and would introduce GUI-specific concepts into a reusable raster module.

## Version history
* **2026/12/7** Embedded Shape/Paint views directly in DrawDesc, removing view-object lifetime and address-stability requirements.
* **2026/12/7** Replaced the initial owning ProgramBuffer design with caller-owned validated Shape/Paint views and direct GPU-page uploads.
* **2026/12/7** Proposed and approved for implementation.

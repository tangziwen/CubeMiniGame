# CubeEngine/EngineSrc/BackEnd

## Role

Platform/window bridge and graphics backend abstraction. Current production path is Vulkan.

## Important Objects

- `RenderBackEndBase`: abstract factory and frame interface for textures, shaders, buffers, render passes, pipelines, stages, framebuffers, materials, frame begin/end, current frame command, swapchain framebuffer access and wireframe capability queries. `createTexture_imp(DeviceTextureDesc)` creates a caller-owned empty texture in Undefined state.
- `RenderBackEndBase::requestScreenshot()` queues the next composed frame for PNG capture, implemented by `VKRenderBackEnd::executeCommandList()` and used by `CornellBoxEntry` for GI comparisons.
- `VKRenderBackEnd`: Vulkan device/swapchain/descriptor/command/pipeline owner and concrete backend factory; maps `ImageFormat` to supported Vulkan formats and validates empty texture format/usage/extent. `prepareFrame()` calls `recreateSwapChain()` when the framebuffer extent changes or image acquisition or presentation reports an outdated or suboptimal swapchain. It returns `FrameStatus::SwapChainRecreated` after rebuilding the screen framebuffers and depth attachment.
- `DeviceCommandList` records typed pass, bind, indexed draw, compute, texture barrier and blit commands in order. Descriptor pointer arrays are copied. Referenced device objects must remain valid through the submission fence.
- `DeviceTextureReadback` reuses a host-visible buffer for tightly packed mip-zero pixels from a 2D color attachment or storage image. `VKRenderBackEnd::executeCommandList()` calls `DeviceCommandList::completeReadbacks()` after the frame fence. Read via `isReady()` and `copyTo()` on the render thread or after flushing it.
- `DeviceRenderStageVK` resolves pipelines, uniforms and descriptors while filling the list. `VKRenderBackEnd::executeCommandList()` owns native command recording, submission, presentation and the fence wait. `DeviceRenderCommandVK::executeCommandList()` translates the list to Vulkan commands.
- `g_RetireDeviceResource()` transfers owned `DeviceResource` objects to `RenderBackEndBase::retireResource()`. `releaseRetiredResources()` destroys them in retirement order after frame completion. A stage owns its pipelines and descriptors. A framebuffer may own its attachments.
- `RenderBackEndBase::waitForFrameResources()` synchronizes in-place buffer writes, shader reload and one-time uploads with the active frame. The render thread bypasses its own wait.
- `RenderBackEnd`: older GL-style facade plus fallback factory surface; still appears in config/debug paths.
- `WindowBackEnd` / `WindowBackEndMgr` / `GLFW_BackEnd`: window loop and platform input source. `setCursorImage` installs a native RGBA cursor with a pixel hotspot. GLFW owns the active handle and releases it on replacement or shutdown.
- `AbstractDevice`: routes platform input through the optional `GameViewport` before forwarding game events to ImGui and `EventMgr`. Owns delta timing, resize, and backend creation.
- `DeviceRenderStage`: backend-neutral stage interface for render/compute passes, binding, draw calls, screen quad/sphere helpers, per-stage pipeline/material caches, neutral vertex layouts for default and custom pipelines, generic backend factories, 16/32-bit indexed draws and view camera propagation to material uniforms.
- `DevicePipeline`, `DeviceMaterial`, `DeviceDescriptor`, `DeviceBuffer`, `DeviceTexture`, `DeviceFrameBuffer`, `DeviceRenderPass`, `DeviceRenderCommand`: backend resource abstractions.
- `DeviceItemBuffer` in `DeviceBuffer.h`: borrowed buffer/offset/size slice; the pool stays in the backend. `DeviceDescriptor::updateUniformByBinding()` copies CPU data into backend-owned storage for the current submission.
- `DeviceTextureDesc::depth` and `TextureUsageEnum::SAMPLE_AND_STORAGE` describe sampled storage volumes, with `VKRenderBackEnd::createTexture_imp()` and `DeviceTextureVK::initEmpty()` selecting the 3D image and view for depths above one.
- `DeviceRenderCommandVK` maps `DeviceTextureUsage::SampledShaderRead` to fragment and compute reads and handles storage image barriers between dispatches.
- `DeviceShaderBindingInfo`: generic shader reflection with engine-defined stage masks; Vulkan shader collections own their shader modules and descriptor layouts. Graph-owned compute shaders are released after cached stages.
- `DeviceItemBuffer` maps just its slice of a uniform buffer. Writes are relative to the start of the slice. `DeviceMemoryPoolVK` keeps VMA upload allocations mapped and flushes non-coherent writes. Per-object pools are allocated at first use.
- `Debug.ShaderDebugInfo` enables the Vulkan non-semantic info extension when supported, embedded source, and shader/pipeline names. `Debug.DisableShaderOptimization` takes effect only with that option. Source filenames come from asset paths. DXC receives variant defines through `-D` so source lines match the files on disk.
- `DeviceShaderVK::compileAndReflect` passes each HLSL entry to DXC with `-E` and reflects SPIR-V through SPIRV-Cross. `DevicePipelineVK` uses the same name in `pName`. Vertex slots use `ATTRIBUTEn` and stage I/O uses `TEXCOORDn`. Matrices are passed in column-major CPU order with `mul(M, v)`. Instance attributes are four columns, transposed once when constructing a matrix from four HLSL rows.
- Material/pass resources use space 0 and per-draw resources use space 1. Each sampled texture `tN` pairs with `sN`. DXC shifts the sampler binding by `DeviceShaderVK::SamplerBindingOffset` and `DeviceDescriptorVK` updates both descriptors from the texture.
- `BackEnd/vk/*`: Vulkan implementations, descriptor-set layout, item-buffer pool, memory pool, shader collection, material, pipeline, render pass/stage/command, texture, framebuffer.
- `BackEnd/gl/*`: legacy GL device resources.

#pragma once

#include "ZEngine/RHI/RHICommon.h"
#include "ZEngine/RHI/RHICommandList.h"

namespace ZEngine {

    struct PassInput {
        std::string resource;
        TextureLayout layout = TextureLayout::SHADER_READ;
    };

    class GraphicsDevice;
    class ResourceManager;

    class RenderGraph {
    public:
        ~RenderGraph() = default;

        virtual void AddResource(const std::string& name, TextureHandle texture, RenderExtent renderExtent, ImageAspectFlags aspectMask, TextureLayout initialLayout, TextureLayout finalLayout) = 0;
        virtual void AddPass(const std::string& name, const std::vector<PassInput>& inputs, const std::vector<AttachmentWrite> colorWrites, std::optional<AttachmentWrite> depthWrites, std::optional<RenderExtent> renderExtent, std::function<void(RHICommandList&)> executeFunc) = 0;

        virtual void Compile() = 0;
        virtual void Execute(RHICommandList& command) = 0;

        virtual void Reset() = 0;

        static Scope<RenderGraph> Create(const Scope<GraphicsDevice>& graphicsDevice, const Scope<ResourceManager>& resourceManager);
    };

}
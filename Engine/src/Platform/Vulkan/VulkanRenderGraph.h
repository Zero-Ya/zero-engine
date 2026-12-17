#pragma once

#include "ZEngine/Renderer/RenderGraph.h"
#include "ZEngine/RHI/RHICommon.h"

#include <vulkan/vulkan_raii.hpp>

namespace ZEngine {

    class VulkanGraphicsDevice;
    class VulkanResourceManager;
    class VulkanCommandList;

    struct Resource {
        std::string name;
        TextureHandle texture;
        RenderExtent renderExtent;

        ImageAspectFlags aspectMask;
        TextureLayout initialLayout;
        TextureLayout finalLayout;
    };

    struct Pass {
        std::string name;
        std::vector<PassInput> inputs;
        std::vector<AttachmentWrite> colorWrites;
        std::optional<AttachmentWrite> depthWrites;
        std::optional<RenderExtent> renderExtent; // Optional override
        std::function<void(RHICommandList& command)> executeFunc;
    };

	class VulkanRenderGraph : public RenderGraph {
    public:
        VulkanRenderGraph(const Scope<GraphicsDevice>& graphicsDevice, const Scope<ResourceManager>& resourceManager);
        ~VulkanRenderGraph() = default;

        // Resource registration interface for declaring all resources used during rendering
        // This method establishes resource metadata without creating actual GPU resources
        void AddResource(const std::string& name, TextureHandle texture, 
            RenderExtent renderExtent, ImageAspectFlags aspectMask,
            TextureLayout initialLayout, TextureLayout finalLayout) override;

        // Pass registration interface for defining rendering operations and their dependencies
        // This method establishes the logical structure of rendering without immediate execution
        void AddPass(const std::string& name,
            const std::vector<PassInput>& inputs,
            const std::vector<AttachmentWrite> colorWrites,
            std::optional<AttachmentWrite> depthWrites,
            std::optional<RenderExtent> renderExtent,
            std::function<void(RHICommandList&)> executeFunc) override;

        // Rendergraph compilation - transforms declarative descriptions into executable pipeline
        // This method performs dependency analysis, resource allocation, and execution planning
        void Compile() override;

        // Resource access interface for retrieving compiled resources
        Resource* GetResource(const std::string& name) {
            auto it = m_Resources.find(name);
            return (it != m_Resources.end()) ? &it->second : nullptr;
        }

        // Rendergraph execution engine - coordinates pass execution with automatic synchronization
        // This method transforms the compiled rendergraph into actual GPU work
        void Execute(RHICommandList&) override;

        void Reset() override;

    private:
        void TransitionImage(
            VulkanCommandList& vkCmdList,
            Resource& res,
            TextureLayout newLayout,
            vk::AccessFlags2 srcAccess,
            vk::AccessFlags2 dstAccess,
            vk::PipelineStageFlags2 srcStage,
            vk::PipelineStageFlags2 dstStage
        );

        void ResolveAttachmentLoadOps();
        vk::ImageAspectFlagBits ConvertAspectMask(ImageAspectFlags aspectMask) const;
        vk::ImageLayout ConvertLayout(TextureLayout layout) const;

    private:
        VulkanGraphicsDevice* m_GraphicsDevice;
        VulkanResourceManager* m_ResourceManager;

        std::unordered_map<std::string, Resource> m_Resources;  // All resources referenced in the graph
        std::vector<Pass> m_Passes;                             // All rendering passes in definition order
        std::vector<size_t> m_ExecutionOrder;                   // Computed optimal execution sequence

        std::vector<vk::raii::Semaphore> semaphores;          // GPU synchronization primitives
        std::vector<std::pair<size_t, size_t>> semaphoreSignalWaitPairs;  // (signaling pass, waiting pass)
	};

}
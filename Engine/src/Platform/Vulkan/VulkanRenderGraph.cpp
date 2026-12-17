#include "VulkanRenderGraph.h"

#include "ZEngine/Core/Application.h"
#include "VulkanGraphicsDevice.h"
#include "VulkanContext.h"

#include "VulkanResourceManager.h"
#include "VulkanCommandList.h"

namespace ZEngine {
    
    Scope<RenderGraph> RenderGraph::Create(const Scope<GraphicsDevice>& graphicsDevice, const Scope<ResourceManager>& resourceManager) {
        return std::make_unique<VulkanRenderGraph>(graphicsDevice, resourceManager);
    }

    VulkanRenderGraph::VulkanRenderGraph(const Scope<GraphicsDevice>& graphicsDevice, const Scope<ResourceManager>& resourceManager) {
        m_GraphicsDevice = static_cast<VulkanGraphicsDevice*>(graphicsDevice.get());
        m_ResourceManager = static_cast<VulkanResourceManager*>(resourceManager.get());
    }

    void VulkanRenderGraph::AddResource(const std::string& name, TextureHandle texture, 
        RenderExtent renderExtent, ImageAspectFlags aspectMask,
        TextureLayout initialLayout, TextureLayout finalLayout)
    {
        Resource resource;
        resource.name = name;
        resource.texture = texture;
        resource.renderExtent = renderExtent;
        resource.aspectMask = aspectMask;
        resource.initialLayout = initialLayout;
        resource.finalLayout = finalLayout;

        m_Resources[name] = resource;
    }

    void VulkanRenderGraph::AddPass(const std::string& name,
        const std::vector<PassInput>& inputs,
        const std::vector<AttachmentWrite> colorWrites,
        std::optional<AttachmentWrite> depthWrites,
        std::optional<RenderExtent> renderExtent,
        std::function<void(RHICommandList&)> executeFunc) {
        Pass pass;
        pass.name = name;
        pass.inputs = inputs;
        pass.colorWrites = colorWrites;
        pass.depthWrites = depthWrites;
        pass.renderExtent = renderExtent;
        pass.executeFunc = executeFunc;

        m_Passes.push_back(pass);
    }

    void VulkanRenderGraph::Compile() {
        auto& context = m_GraphicsDevice->GetContext();
        auto& device = context.GetDevice();

        m_ExecutionOrder.clear();

        std::vector<std::vector<size_t>> dependencies(m_Passes.size()); // What each pass depends on
        // Track which pass produces each resource (write-after-write dependencies)
        std::unordered_map<std::string, size_t> resourceWriters;

        for (size_t i = 0; i < m_Passes.size(); ++i) {
            for (const auto& write : m_Passes[i].colorWrites) {
                resourceWriters[write.resource] = i;
            }
            if (m_Passes[i].depthWrites.has_value()) {
                resourceWriters[m_Passes[i].depthWrites->resource] = i;
            }
        }

        for (size_t i = 0; i < m_Passes.size(); ++i) {
            for (const auto& input : m_Passes[i].inputs) {
                auto it = resourceWriters.find(input.resource);
                if (it != resourceWriters.end() && it->second != i) {
                    dependencies[i].push_back(it->second);
                }
            }
        }

        std::vector<bool> visited(m_Passes.size(), false); // Track completed nodes
        std::vector<bool> inStack(m_Passes.size(), false); // Track current recursion path

        std::function<void(size_t)> visit = [&](size_t node) {
            if (inStack[node]) {
                throw std::runtime_error("Cycle detected in rendergraph");
            }

            if (visited[node]) {
                return; // Already processed this node and its dependencies
            }

            inStack[node] = true; // Mark as currently being processed
            // Recursively process all passes this one depends on first (post-order traversal),
            // so a producer is always pushed onto executionOrder before its consumers.
            for (auto dependency : dependencies[node]) {
                visit(dependency);
            }

            inStack[node] = false; // Remove from current path
            visited[node] = true; // Mark as completely processed
            m_ExecutionOrder.push_back(node); // Add to execution sequence
        };

        // Process all unvisited nodes to handle disconnected graph components
        for (size_t i = 0; i < m_Passes.size(); ++i) {
            if (!visited[i]) {
                visit(i);
            }
        }

        ResolveAttachmentLoadOps();
    }

    void VulkanRenderGraph::Execute(RHICommandList& cmdList) {
        auto& vkCmdList = static_cast<VulkanCommandList&>(cmdList);

        for (auto passIdx : m_ExecutionOrder) {
            const auto& pass = m_Passes[passIdx];

            // Transition input resources to shader-readable layouts (or present layout)
            for (const auto& input : pass.inputs) {
                auto& resource = m_Resources[input.resource];

                if (input.layout == TextureLayout::PRESENT_SRC) {
                    TransitionImage(
                        vkCmdList,
                        resource,
                        TextureLayout::PRESENT_SRC,
                        vk::AccessFlagBits2::eColorAttachmentWrite,
                        vk::AccessFlagBits2::eNone,
                        vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                        vk::PipelineStageFlagBits2::eBottomOfPipe
                    );
                }
                else {
                    TransitionImage(
                        vkCmdList,
                        resource,
                        TextureLayout::SHADER_READ,
                        vk::AccessFlagBits2::eColorAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                        vk::AccessFlagBits2::eShaderRead,
                        vk::PipelineStageFlagBits2::eColorAttachmentOutput | vk::PipelineStageFlagBits2::eLateFragmentTests,
                        vk::PipelineStageFlagBits2::eFragmentShader
                    );
                }

            }

            // Transition output resources to render target layouts
            for (const auto& write : pass.colorWrites) {
                auto& resource = m_Resources.at(write.resource);

                TransitionImage(
                    vkCmdList,
                    resource,
                    TextureLayout::COLOR_ATTACHMENT,
                    vk::AccessFlagBits2::eShaderRead,
                    vk::AccessFlagBits2::eColorAttachmentWrite,
                    vk::PipelineStageFlagBits2::eFragmentShader,
                    vk::PipelineStageFlagBits2::eColorAttachmentOutput
                );
            }

            if (pass.depthWrites.has_value()) {
                auto& resource = m_Resources.at(pass.depthWrites->resource);
                TransitionImage(
                    vkCmdList,
                    resource,
                    TextureLayout::DEPTH_ATTACHMENT,
                    vk::AccessFlagBits2::eShaderRead,
                    vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                    vk::PipelineStageFlagBits2::eFragmentShader,
                    vk::PipelineStageFlagBits2::eEarlyFragmentTests
                );
            }



            RenderingInfo renderingInfo {};
            for (const auto& write : pass.colorWrites) {
                const auto& res = m_Resources.at(write.resource);
                if (res.renderExtent.renderWidth == 0 || res.renderExtent.renderHeight == 0) {
                    renderingInfo.renderExtent = res.renderExtent;
                }

                ColorAttachmentInfo colorAttachment;
                colorAttachment.texture = res.texture;
                colorAttachment.resource = res.name;
                colorAttachment.clearOnFirstWrite = true;
                colorAttachment.loadOp = write.loadOp;
                colorAttachment.storeOp = write.storeOp;
                colorAttachment.clearValue = write.clearValue;

                renderingInfo.colorAttachments.push_back(colorAttachment);
            }

            vk::RenderingAttachmentInfo depthAttachment{};
            const bool hasDepth = pass.depthWrites.has_value();
            if (hasDepth) {
                const auto& dWrite = *pass.depthWrites;
                const auto& res = m_Resources.at(dWrite.resource);
                if (renderingInfo.renderExtent.renderWidth == 0 || renderingInfo.renderExtent.renderHeight == 0) {
                    renderingInfo.renderExtent = res.renderExtent;
                }

                DepthAttachmentInfo depthAttachment;
                depthAttachment.texture = res.texture;
                depthAttachment.resource = res.name;
                depthAttachment.clearOnFirstWrite = true;
                depthAttachment.loadOp = dWrite.loadOp;
                depthAttachment.storeOp = dWrite.storeOp;
                depthAttachment.clearValue = dWrite.clearValue;

                renderingInfo.depthAttachment = depthAttachment;
            }

            if (pass.renderExtent.has_value()) {
                renderingInfo.renderExtent = *pass.renderExtent;
            }

            const bool hasRasterAttachments = !renderingInfo.colorAttachments.empty() || hasDepth;

            // Dynamic rendering
            if (hasRasterAttachments) {
                cmdList.BeginRendering(renderingInfo);

                cmdList.SetViewport(0, 0, renderingInfo.renderExtent.renderWidth, renderingInfo.renderExtent.renderHeight);
                cmdList.SetScissor(0, 0, renderingInfo.renderExtent.renderWidth, renderingInfo.renderExtent.renderHeight);
                // SetClearColor
            }

            // Execute pass recording
            pass.executeFunc(cmdList);

            if (hasRasterAttachments) {
                cmdList.EndRendering();
            }
        }

        for (auto& [name, res] : m_Resources) {
            if (res.initialLayout != res.finalLayout) {
                TransitionImage(
                    vkCmdList,
                    res,
                    res.finalLayout,
                    vk::AccessFlagBits2::eColorAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eShaderRead,
                    vk::AccessFlagBits2::eMemoryRead,
                    vk::PipelineStageFlagBits2::eAllGraphics,
                    vk::PipelineStageFlagBits2::eBottomOfPipe
                );
            }
        }

    }

    void VulkanRenderGraph::Reset() {
        m_Passes.clear();
        m_Resources.clear();
        m_ExecutionOrder.clear();
    }

    void VulkanRenderGraph::TransitionImage(
        VulkanCommandList& vkCmdList,
        Resource& res,
        TextureLayout newLayout,
        vk::AccessFlags2 srcAccess,
        vk::AccessFlags2 dstAccess,
        vk::PipelineStageFlags2 srcStage,
        vk::PipelineStageFlags2 dstStage
    ) {
        if (res.initialLayout == newLayout) {
            return;
        }

        vk::Image image;
        if (res.texture.IsExternal()) {
            auto rawResource = m_ResourceManager->ResolveExternal(res.texture);
            image = rawResource->image;
        }
        else {
            auto rawResource = m_ResourceManager->ResolveTexture(res.texture);
            image = rawResource->image;
        }

        vk::ImageMemoryBarrier2 barrier{};
        barrier.setSrcStageMask(srcStage)
               .setSrcAccessMask(srcAccess)
               .setDstStageMask(dstStage)
               .setDstAccessMask(dstAccess)
               .setOldLayout(ConvertLayout(res.initialLayout))
               .setNewLayout(ConvertLayout(newLayout))
               .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
               .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
               .setImage(image)
               .setSubresourceRange({ ConvertAspectMask(res.aspectMask), 0, 1, 0, 1 });

        vk::DependencyInfo depInfo{};
        depInfo.setImageMemoryBarrierCount(1)
               .setPImageMemoryBarriers(&barrier);

        vkCmdList.GetCommandBuffer().pipelineBarrier2(depInfo);
        res.initialLayout = newLayout;
    }

    void VulkanRenderGraph::ResolveAttachmentLoadOps() {
        std::unordered_set<std::string> seenWriters;

        for (size_t passIdx : m_ExecutionOrder) {
            auto& pass = m_Passes[passIdx];

            for (auto& write : pass.colorWrites) {
                const bool isFirstWrite = seenWriters.insert(write.resource).second;
                write.loadOp = (isFirstWrite && write.clearOnFirstWrite)
                    ? AttachmentLoadOp::Clear
                    : AttachmentLoadOp::Load;
            }

            if (pass.depthWrites.has_value()) {
                auto& dWrite = *pass.depthWrites;
                const bool isFirstWrite = seenWriters.insert(dWrite.resource).second;
                dWrite.loadOp = (isFirstWrite && dWrite.clearOnFirstWrite)
                    ? AttachmentLoadOp::Clear
                    : AttachmentLoadOp::Load;
            }
        }
    }

    vk::ImageAspectFlagBits VulkanRenderGraph::ConvertAspectMask(ImageAspectFlags aspectMask) const {
        switch (aspectMask) {
            case ImageAspectFlags::Color:   return vk::ImageAspectFlagBits::eColor;
            case ImageAspectFlags::Depth:   return vk::ImageAspectFlagBits::eDepth;
            case ImageAspectFlags::Stencil: return vk::ImageAspectFlagBits::eStencil;
            default:                        return vk::ImageAspectFlagBits::eNone;
        }
    }

    vk::ImageLayout VulkanRenderGraph::ConvertLayout(TextureLayout layout) const {
        switch (layout) {
            case TextureLayout::GENERAL:          return vk::ImageLayout::eGeneral;
            case TextureLayout::COLOR_ATTACHMENT: return vk::ImageLayout::eColorAttachmentOptimal;
            case TextureLayout::DEPTH_ATTACHMENT: return vk::ImageLayout::eDepthStencilAttachmentOptimal;
            case TextureLayout::SHADER_READ:      return vk::ImageLayout::eShaderReadOnlyOptimal;
            case TextureLayout::TRANSFER_SRC:     return vk::ImageLayout::eTransferSrcOptimal;
            case TextureLayout::TRANSFER_DST:     return vk::ImageLayout::eTransferDstOptimal;
            case TextureLayout::PRESENT_SRC:      return vk::ImageLayout::ePresentSrcKHR;
            case TextureLayout::UNDEFINED:
            default:                              return vk::ImageLayout::eUndefined;
        }
    }

}
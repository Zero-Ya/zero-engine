#include "VulkanCommandList.h"

#include "VulkanGraphicsDevice.h"
#include "VulkanResourceManager.h"

namespace ZEngine {

    void VulkanCommandList::Init(VulkanGraphicsDevice* graphicsDevice) {
        m_GraphicsDevice = graphicsDevice;
    }

    void VulkanCommandList::SetTargetCommandBuffer(const vk::raii::CommandBuffer& commandBuffer) {
        m_CommandBuffer = commandBuffer;
    }

    void VulkanCommandList::SetResourceManager(const Scope<ResourceManager>& resourceManager) {
        auto vulkanResourceManager = static_cast<VulkanResourceManager*>(resourceManager.get());
        m_ResourceManager = vulkanResourceManager;
    }

    void VulkanCommandList::BeginRendering(const RenderingInfo& renderingInfo) {

        vk::ImageView colorImageView;
         vk::RenderingAttachmentInfo colorAttachmentInfo {};

        if (!renderingInfo.colorAttachments.empty()) {
            if (renderingInfo.colorAttachments[0].texture.IsExternal()) {
                auto colorTextureResource = m_ResourceManager->ResolveExternal(renderingInfo.colorAttachments[0].texture);
                colorImageView = colorTextureResource->imageView;
            }
            else {
                auto colorTextureResource = m_ResourceManager->ResolveTexture(renderingInfo.colorAttachments[0].texture);
                colorImageView = colorTextureResource->imageView;
            }

            colorAttachmentInfo.imageView = colorImageView;
            colorAttachmentInfo.imageLayout = ConvertLayout(renderingInfo.colorAttachments[0].layout);
            colorAttachmentInfo.loadOp = ConvertLoadOp(renderingInfo.colorAttachments[0].loadOp);
            colorAttachmentInfo.storeOp = ConvertStoreOp(renderingInfo.colorAttachments[0].storeOp);
            colorAttachmentInfo.clearValue = vk::ClearColorValue{ 0.0f, 0.0f, 0.0f, 1.0f };
        }

        vk::ImageView depthImageView;
        vk::RenderingAttachmentInfo depthAttachmentInfo {};

        if (renderingInfo.depthAttachment.has_value()) {
            auto& depthAttachmentVal = renderingInfo.depthAttachment.value();

            if (depthAttachmentVal.texture.IsExternal()) {
                auto depthTextureResource = m_ResourceManager->ResolveExternal(depthAttachmentVal.texture);
                depthImageView = depthTextureResource->imageView;
            }
            else {
                auto depthTextureResource = m_ResourceManager->ResolveTexture(depthAttachmentVal.texture);
                depthImageView = depthTextureResource->imageView;
            }

            depthAttachmentInfo.imageView = depthImageView;
            depthAttachmentInfo.imageLayout = ConvertLayout(renderingInfo.depthAttachment.value().layout);
            depthAttachmentInfo.loadOp = ConvertLoadOp(renderingInfo.depthAttachment.value().loadOp);
            depthAttachmentInfo.storeOp = ConvertStoreOp(renderingInfo.depthAttachment.value().storeOp);
            depthAttachmentInfo.clearValue = vk::ClearDepthStencilValue(1.0f, 0);
        }

        vk::RenderingInfo vkRenderingInfo {
            .renderArea = vk::Rect2D{ vk::Offset2D{0, 0}, { renderingInfo.renderExtent.renderWidth, renderingInfo.renderExtent.renderHeight } },
            .layerCount = 1,
            .colorAttachmentCount = static_cast<uint32_t>(renderingInfo.colorAttachments.size()),
            .pColorAttachments = renderingInfo.colorAttachments.empty() ? nullptr : &colorAttachmentInfo,
            .pDepthAttachment = !renderingInfo.depthAttachment.has_value() ? nullptr : &depthAttachmentInfo
        };

        m_CommandBuffer.beginRendering(vkRenderingInfo);
    }

    void VulkanCommandList::EndRendering() {
        m_CommandBuffer.endRendering();
    }

    void VulkanCommandList::SetViewport(float x, float y, float width, float height, float minDepth, float maxDepth) {
        vk::Viewport viewport { float(x), float(height), static_cast<float>(width), -(static_cast<float>(height)), minDepth, maxDepth };
        m_CommandBuffer.setViewport(0, { viewport });
    }

    void VulkanCommandList::SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) {
        vk::Rect2D scissor { { (int32_t)x, (int32_t)y }, { width, height } };
        m_CommandBuffer.setScissor(0, { scissor });
    }

    void VulkanCommandList::BindPipeline(const PipelineHandle& pipelineHandle) {

    }

    void VulkanCommandList::BindVertexBuffer(BufferHandle buffer, uint64_t offset) {
        auto bufferResource = m_ResourceManager->ResolveBuffer(buffer);
        vk::Buffer vkBuffer = bufferResource->buffer;
        m_CommandBuffer.bindVertexBuffers(0, { vkBuffer }, { offset });
    }

    void VulkanCommandList::BindIndexBuffer(BufferHandle buffer, uint64_t offset, IndexType indexType) {
        auto bufferResource = m_ResourceManager->ResolveBuffer(buffer);
        vk::Buffer vkBuffer = bufferResource->buffer;
        vk::IndexType vkIndexType = (indexType == IndexType::UINT32) ? vk::IndexType::eUint32 : vk::IndexType::eUint16;
        m_CommandBuffer.bindIndexBuffer(vkBuffer, offset, vkIndexType);
    }

    void VulkanCommandList::PushConstants(uint32_t stageFlags, uint32_t offset, uint32_t size, const void* pValues) {
        //m_CommandBuffer.pushConstants(nullptr, static_cast<vk::ShaderStageFlags>(stageFlags), offset, size, pValues);
    }

    void VulkanCommandList::DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) {
        m_CommandBuffer.drawIndexed(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }

    void VulkanCommandList::Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) {
        m_CommandBuffer.draw(vertexCount, instanceCount, firstVertex, firstInstance);
    }

    vk::ImageLayout VulkanCommandList::ConvertLayout(TextureLayout layout) const {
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
    vk::AttachmentLoadOp VulkanCommandList::ConvertLoadOp(AttachmentLoadOp loadOp) const {
        switch (loadOp) {
            case AttachmentLoadOp::Clear:    return vk::AttachmentLoadOp::eClear;
            case AttachmentLoadOp::DontCare: return vk::AttachmentLoadOp::eDontCare;
            case AttachmentLoadOp::Load:     return vk::AttachmentLoadOp::eLoad;
            case AttachmentLoadOp::None:     return vk::AttachmentLoadOp::eNone;
            default:                         return vk::AttachmentLoadOp::eNone;
        }
    }
    vk::AttachmentStoreOp VulkanCommandList::ConvertStoreOp(AttachmentStoreOp storeOp) const {
        switch (storeOp) {
            case AttachmentStoreOp::DontCare: return vk::AttachmentStoreOp::eDontCare;
            case AttachmentStoreOp::None:     return vk::AttachmentStoreOp::eNone;
            case AttachmentStoreOp::Store:    return vk::AttachmentStoreOp::eStore;
            default:                          return vk::AttachmentStoreOp::eNone;
        }
    }

}
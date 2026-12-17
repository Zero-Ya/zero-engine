#pragma once

namespace ZEngine {

    // 20 bits for Index, 12 bits for Generation
    constexpr uint32_t HANDLE_INDEX_BITS = 20;
    constexpr uint32_t HANDLE_INDEX_MASK = (1u << HANDLE_INDEX_BITS) - 1u;
    constexpr uint32_t HANDLE_GEN_MASK = (1u << (32 - HANDLE_INDEX_BITS)) - 1u; // 11 bits for gen now (32 - 20 - 1 = 11)
    constexpr uint32_t HANDLE_EXTERNAL_BIT = 1u << 31; // Bit 31 flag

    // Opaque handle types
    struct TextureHandle {
        uint32_t id = std::numeric_limits<uint32_t>::max();

        constexpr uint32_t GetIndex() const { return id & HANDLE_INDEX_MASK; }
        constexpr uint32_t GetGeneration() const { return (id >> HANDLE_INDEX_BITS) & HANDLE_GEN_MASK; }

        constexpr bool IsValid() const { return id != std::numeric_limits<uint32_t>::max(); }
        constexpr bool IsExternal() const { return (id & HANDLE_EXTERNAL_BIT) != 0; }

        constexpr bool operator==(const TextureHandle& other) const { return id == other.id; }
        constexpr bool operator!=(const TextureHandle& other) const { return id != other.id; }

        // Factory method for regular pool-allocated assets
        static constexpr TextureHandle Make(uint32_t index, uint32_t generation) {
            return TextureHandle{ (index & HANDLE_INDEX_MASK) | ((generation & HANDLE_GEN_MASK) << HANDLE_INDEX_BITS) };
        }

        // Factory method for external resources
        static constexpr TextureHandle MakeExternal(uint32_t externalID) {
            return TextureHandle{
                HANDLE_EXTERNAL_BIT | (externalID & HANDLE_INDEX_MASK)
            };
        }
    };

    struct BufferHandle {
        uint32_t id = std::numeric_limits<uint32_t>::max();

        constexpr uint32_t GetIndex() const { return id & HANDLE_INDEX_MASK; }
        constexpr uint32_t GetGeneration() const { return (id >> HANDLE_INDEX_BITS) & HANDLE_GEN_MASK; }

        constexpr bool IsValid() const { return id != std::numeric_limits<uint32_t>::max(); }
        constexpr bool operator==(const BufferHandle& other) const { return id == other.id; }
        constexpr bool operator!=(const BufferHandle& other) const { return id != other.id; }

        static constexpr BufferHandle Make(uint32_t index, uint32_t generation) {
            return BufferHandle{ (index & HANDLE_INDEX_MASK) | ((generation & HANDLE_GEN_MASK) << HANDLE_INDEX_BITS) };
        }
    };

    struct SamplerHandle {
        uint32_t id = std::numeric_limits<uint32_t>::max();

        constexpr uint32_t GetIndex() const { return id & HANDLE_INDEX_MASK; }
        constexpr uint32_t GetGeneration() const { return (id >> HANDLE_INDEX_BITS) & HANDLE_GEN_MASK; }

        constexpr bool IsValid() const { return id != std::numeric_limits<uint32_t>::max(); }
        constexpr bool operator==(const SamplerHandle& other) const { return id == other.id; }
        constexpr bool operator!=(const SamplerHandle& other) const { return id != other.id; }

        static constexpr SamplerHandle Make(uint32_t index, uint32_t generation) {
            return SamplerHandle{ (index & HANDLE_INDEX_MASK) | ((generation & HANDLE_GEN_MASK) << HANDLE_INDEX_BITS) };
        }
    };

    // Reserved Pseudo-handles for swapchain targets
    inline constexpr TextureHandle SWAPCHAIN_TEXTURE_HANDLE { 0xFFFFFFFF };
    inline constexpr TextureHandle SWAPCHAIN_DEPTH_HANDLE { 0xFFFFFFFE };

    inline constexpr uint32_t SWAPCHAIN_TEXTURE_ID{ 0 };
    inline constexpr uint32_t SWAPCHAIN_DEPTH_ID{ 1 };

    struct PipelineHandle {
        uint64_t id = 0;
        bool IsValid() const { return id != 0; }
        bool operator==(const PipelineHandle& other) const { return id == other.id; }
        bool operator!=(const PipelineHandle& other) const { return id != other.id; }
    };

    // RHI Enums

    // Buffer usage flags
    enum class BufferUsageFlags : uint32_t {
        VertexBuffer = 1 << 0,
        IndexBuffer = 1 << 1,
        UniformBuffer = 1 << 2,
        StorageBuffer = 1 << 3,
        TransferSrc = 1 << 4,
        TransferDst = 1 << 5
    };

    inline BufferUsageFlags operator|(BufferUsageFlags a, BufferUsageFlags b) {
        return static_cast<BufferUsageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }

    inline BufferUsageFlags& operator|=(BufferUsageFlags& a, BufferUsageFlags b) {
        a = a | b;
        return a;
    }

    inline constexpr BufferUsageFlags operator&(BufferUsageFlags a, BufferUsageFlags b) {
        return static_cast<BufferUsageFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }

    inline constexpr bool HasFlag(BufferUsageFlags flags, BufferUsageFlags flag) {
        return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(flag)) != 0;
    }
    //

    struct BufferCreateInfo {
        uint64_t size = 0;
        BufferUsageFlags usageFlags;
        bool isHostVisible = false; // Persistent mapping flag
    };

    enum class TextureFormat {
        UNDEFINED,
        RGBA8_UNORM,
        BGRA8_UNORM,
        RGBA8_SRGB,
        BGRA8_SRGB,
        D32_FLOAT,
        D24_UNORM_S8_UINT,
        BC7_UNORM,
        BC7_SRBG
    };

    // Texture usage flags
    enum class TextureUsageFlags : uint32_t {
        Sampled = 1 << 0,
        ColorAttachment = 1 << 1,
        DepthAttachment = 1 << 2,
        TransferSrc = 1 << 3,
        TransferDst = 1 << 4
    };

    inline constexpr TextureUsageFlags operator|(TextureUsageFlags a, TextureUsageFlags b) {
        return static_cast<TextureUsageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }

    inline TextureUsageFlags& operator|=(TextureUsageFlags& a, TextureUsageFlags b) {
        a = a | b;
        return a;
    }

    inline constexpr TextureUsageFlags operator&(TextureUsageFlags a, TextureUsageFlags b) {
        return static_cast<TextureUsageFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }

    inline constexpr bool HasFlag(TextureUsageFlags flags, TextureUsageFlags flag) {
        return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(flag)) != 0;
    }
    //

    struct TextureCreateInfo {
        uint32_t width = 0;
        uint32_t height = 0;
        TextureFormat format = TextureFormat::RGBA8_UNORM;
        TextureUsageFlags usageFlags;
        uint32_t levelCount = 1;
    };

    enum class TextureLayout {
        UNDEFINED,
        GENERAL,
        COLOR_ATTACHMENT,
        DEPTH_ATTACHMENT,
        SHADER_READ,
        TRANSFER_SRC,
        TRANSFER_DST,
        PRESENT_SRC
    };

    enum class IndexType {
        UINT16,
        UINT32
    };

    enum class ShaderStageFlags : uint32_t {
        None     = 0,
        Vertex   = 1 << 0,
        Fragment = 1 << 1,
        Compute  = 1 << 2,
        All      = Vertex | Fragment | Compute
    };

    inline ShaderStageFlags operator|(ShaderStageFlags a, ShaderStageFlags b) {
        return static_cast<ShaderStageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }

    // Attachment infos for dynamic rendering
    struct ClearColorValue {
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
        float a = 1.0f;
    };

    enum class AttachmentLoadOp {
        Clear,
        DontCare,
        Load,
        None
    };

    enum class AttachmentStoreOp {
        Store,
        DontCare,
        None
    };

    struct AttachmentWrite {
        std::string resource;
        bool clearOnFirstWrite = true;
        AttachmentLoadOp loadOp = AttachmentLoadOp::Load;
        AttachmentStoreOp storeOp = AttachmentStoreOp::Store;
        ClearColorValue clearValue{ 1.0f, 0.0f, 0.0f, 1.0f };
    };

    struct RenderExtent {
        uint32_t renderWidth = 0;
        uint32_t renderHeight = 0;
    };

    enum class ImageAspectFlags {
        Color,
        Depth,
        Stencil
    };

    inline ImageAspectFlags operator|(ImageAspectFlags a, ImageAspectFlags b) {
        return static_cast<ImageAspectFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }

    struct ColorAttachmentInfo {
        TextureHandle texture;
        TextureLayout layout = TextureLayout::COLOR_ATTACHMENT;

        std::string resource;
        bool clearOnFirstWrite = true;
        AttachmentLoadOp loadOp = AttachmentLoadOp::Load;
        AttachmentStoreOp storeOp = AttachmentStoreOp::Store;
        ClearColorValue clearValue { 1.0f, 0.0f, 0.0f, 1.0f };
    };

    struct DepthAttachmentInfo {
        TextureHandle texture;
        TextureLayout layout = TextureLayout::DEPTH_ATTACHMENT;

        std::string resource;
        bool clearOnFirstWrite = true;
        AttachmentLoadOp loadOp = AttachmentLoadOp::Load;
        AttachmentStoreOp storeOp = AttachmentStoreOp::Store;
        ClearColorValue clearValue { 1.0f, 0.0f, 0.0f, 1.0f };

        float clearDepth = 1.0f;
        uint32_t clearStencil = 0;
    };

    struct RenderingInfo {
        std::vector<ColorAttachmentInfo> colorAttachments;
        std::optional<DepthAttachmentInfo> depthAttachment;
        RenderExtent renderExtent;
    };

}
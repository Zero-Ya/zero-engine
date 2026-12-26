#include "ZEngine.h"
#include "ZEngine/Core/EntryPoint.h"

#include <glm/gtc/matrix_transform.hpp>

#include "Sandbox2D.h"

class TestLayer : public ZEngine::Layer {
public:
	TestLayer()
		: Layer("Test"), m_CameraController(1280.0f / 720.0f)
	{
		auto& app = ZEngine::Application::Get();
		auto& graphicsDevice = app.GetGraphicsDevice();
		auto& commandList = graphicsDevice->GetMainCommandList();

		auto& bindlessManager = app.GetBindlessManager();
		auto& resourceManager = app.GetResourceManager();

		commandList.SetResourceManager(resourceManager);

		// Render graph
		m_RenderGraph = ZEngine::RenderGraph::Create(graphicsDevice, resourceManager);

		// Model loader
		m_ModelLoader = ZEngine::ModelLoader::Create(graphicsDevice, resourceManager, bindlessManager);

		// Scene renderer
		m_SceneRenderer = ZEngine::SceneRenderer::Create(graphicsDevice, resourceManager, bindlessManager);

		// Create swapchain texture and depth handle
		m_SwapchainTextureHandle = ZEngine::TextureHandle::MakeExternal(ZEngine::SWAPCHAIN_TEXTURE_ID);
		m_SwapchainDepthHandle = ZEngine::TextureHandle::MakeExternal(ZEngine::SWAPCHAIN_DEPTH_ID);

		// Shader
		auto m_BistroShader = m_ShaderLibrary.Load("Model Shader", "ModelShader.spv");
		auto m_ShadowShader = m_ShaderLibrary.Load("Shadow Shader", "ShadowShader.spv");
		auto m_SkyboxShader = m_ShaderLibrary.Load("Skybox Shader", "SkyboxShader.spv");

		// Layouts for pipeline states
		ZEngine::BufferLayout modelLayout = {
			{ ZEngine::ShaderDataType::Float3, "position" },
			{ ZEngine::ShaderDataType::Float3, "normal" },
			{ ZEngine::ShaderDataType::Float2, "uv" }
		};

		ZEngine::BufferLayout shadowLayout = {
			{ ZEngine::ShaderDataType::Float3, "position"}
		};

		// Model pipeline state
		ZEngine::PipelineSpecification modelSpec { m_BistroShader, modelLayout, false, false };
		m_ModelPipeline = ZEngine::PipelineState::Create(modelSpec);

		// Skybox pipeline state
		ZEngine::PipelineSpecification skyboxSpec { m_SkyboxShader, {}, false, false };

		// Shadow map and pipeline state
		ZEngine::PipelineSpecification shadowSpec{ m_ShadowShader, shadowLayout, false, false };
		m_ShadowMap = ZEngine::ShadowMap::Create(graphicsDevice, bindlessManager, resourceManager);
		m_ShadowMapTexture = m_ShadowMap->Init(shadowSpec);

		// Model loading
		m_Model = m_ModelLoader->LoadModel(ASSETS_DIR"/models/AutumnHouseModel/scene.gltf").value();
		//m_Model = m_ModelLoader->LoadModel(ASSETS_DIR"/models/SponzaModel/Sponza.gltf").value();
		//m_Model = m_ModelLoader->LoadModel(ASSETS_DIR"/models/ChessGameModel/glTF/ABeautifulGame.gltf").value();
		//m_Model = m_ModelLoader->LoadModel(ASSETS_DIR"/models/BistroModel/BistroExterior.gltf").value();

		// Skybox
		std::vector<std::string> skyboxTextures = {
			ASSETS_DIR"/textures/skybox/right.jpg",
			ASSETS_DIR"/textures/skybox/left.jpg",
			ASSETS_DIR"/textures/skybox/top.jpg",
			ASSETS_DIR"/textures/skybox/bottom.jpg",
			ASSETS_DIR"/textures/skybox/front.jpg",
			ASSETS_DIR"/textures/skybox/back.jpg",
		};
		m_Cubemap = ZEngine::Cubemap::Create(graphicsDevice, bindlessManager, resourceManager);
		m_Cubemap->LoadCubemap(skyboxTextures);
		m_Cubemap->Init(skyboxSpec);

		// Directional lighting
		m_DirectionalLight = {
			.direction = glm::vec3(0.2f, -1.0f, -0.5f),
			.intensity = 2.0f,
			.color = glm::vec3(1.0f, 1.0f, 1.0f)
		};
	}

	void OnUpdate(ZEngine::Timestep ts) override {
		// Update
		m_CameraController.OnUpdate(ts);

		// Render
		auto& app = ZEngine::Application::Get();
		auto& graphicsDevice = app.GetGraphicsDevice();
		auto& commandList = graphicsDevice->GetMainCommandList();
		auto& resourceManager = app.GetResourceManager();

		resourceManager->ImportExternalResources();

		m_SceneRenderer->BeginFrame();
		m_SceneRenderer->SubmitModel(m_Model, glm::mat4(1.0f));

		// Clear at the start of the frame
		m_RenderGraph->Reset();
		
		// Import external textures into the graph
		m_RenderGraph->AddResource(
			"ShadowMap",
			m_ShadowMapTexture,
			ZEngine::RenderExtent{ .renderWidth = 2048, .renderHeight = 2048 },
			ZEngine::ImageAspectFlags::Depth,
			ZEngine::TextureLayout::UNDEFINED,
			ZEngine::TextureLayout::SHADER_READ
		);

		m_RenderGraph->AddResource(
			"SwapchainColor",
			m_SwapchainTextureHandle,
			ZEngine::RenderExtent{ .renderWidth = app.GetWindow().GetWidth(), .renderHeight = app.GetWindow().GetHeight() },
			ZEngine::ImageAspectFlags::Color,
			ZEngine::TextureLayout::UNDEFINED,
			ZEngine::TextureLayout::PRESENT_SRC // Automatically transitions to present at frame end
		);

		m_RenderGraph->AddResource(
			"SwapchainDepth",
			m_SwapchainDepthHandle,
			ZEngine::RenderExtent{ .renderWidth = app.GetWindow().GetWidth(), .renderHeight = app.GetWindow().GetHeight() },
			ZEngine::ImageAspectFlags::Depth,
			ZEngine::TextureLayout::UNDEFINED,
			ZEngine::TextureLayout::DEPTH_ATTACHMENT
		);

		// Add passes
		m_RenderGraph->AddPass(
			"ShadowPass", // Name
			{}, // Inputs
			{}, // Color attachments (None)
			ZEngine::AttachmentWrite { .resource = "ShadowMap", .clearOnFirstWrite = true, .storeOp = ZEngine::AttachmentStoreOp::Store }, // Depth attachment
			ZEngine::RenderExtent { .renderWidth = 2048, .renderHeight = 2048 }, // Render extent

			[&](ZEngine::RHICommandList& command) {
				glm::mat4 lightSpaceMatrix = m_SceneRenderer->ComputeLightSpaceMatrix(m_DirectionalLight, m_CameraController.GetCamera());
				m_SceneRenderer->RecordShadowPass(command, m_ShadowMap, lightSpaceMatrix);
			}
		);

		m_RenderGraph->AddPass(
			"OpaquePass",
			{ ZEngine::PassInput { .resource = "ShadowMap" } }, // Inputs (depends on ShadowPass)
			{ ZEngine::AttachmentWrite {.resource = "SwapchainColor", .clearOnFirstWrite = true } },
			ZEngine::AttachmentWrite { .resource = "SwapchainDepth", .clearOnFirstWrite = true  },
			std::nullopt,

			[&](ZEngine::RHICommandList& command) {
				glm::mat4 lightSpaceMatrix = m_SceneRenderer->ComputeLightSpaceMatrix(m_DirectionalLight, m_CameraController.GetCamera());
				m_SceneRenderer->UpdateSceneBuffers(m_DirectionalLight, m_CameraController.GetCamera(), lightSpaceMatrix);

				m_SceneRenderer->SetPipeline(m_ModelPipeline);
				m_SceneRenderer->RecordOpaquePass(command, m_ShadowMap);
			}
		);

		m_RenderGraph->AddPass(
			"SkyboxPass",
			{},
			{ ZEngine::AttachmentWrite {.resource = "SwapchainColor", .clearOnFirstWrite = false } },
			ZEngine::AttachmentWrite{ .resource = "SwapchainDepth", .clearOnFirstWrite = false },
			std::nullopt,

			[&](ZEngine::RHICommandList& command) {
				m_SceneRenderer->RecordSkyboxPass(command, m_Cubemap);
			}
		);

		m_RenderGraph->AddPass(
			"ImGuiPass",
			{},
			{ ZEngine::AttachmentWrite {.resource = "SwapchainColor", .clearOnFirstWrite = false } },
			std::nullopt,
			ZEngine::RenderExtent{ .renderWidth = app.GetWindow().GetWidth(), .renderHeight = app.GetWindow().GetHeight() },
		
			[&](ZEngine::RHICommandList& command) {
				auto imGuiLayer = app.GetImGuiLayer();
				imGuiLayer->Begin();
				imGuiLayer->OnImGuiRender(m_DirectionalLight);
				imGuiLayer->ProfilerRender();
				imGuiLayer->End();
			}
		);

		m_RenderGraph->AddPass(
			"PresentPass",
			{ ZEngine::PassInput {.resource = "SwapchainColor", .layout = ZEngine::TextureLayout::PRESENT_SRC } },
			{},
			std::nullopt,
			std::nullopt,

			[&](ZEngine::RHICommandList& command) {
				// No commands needed; finalLayout transition handles presentation prep
			}
		);

		// Compile DAG and execute
		m_RenderGraph->Compile();
		m_RenderGraph->Execute(commandList);
	}

	void OnEvent(ZEngine::Event& e) override {
		m_CameraController.OnEvent(e);
	}

private:
	ZEngine::ShaderLibrary m_ShaderLibrary;
	ZEngine::Ref<ZEngine::PipelineState> m_ModelPipeline;
	ZEngine::Model m_Model;
	ZEngine::DirectionalLight m_DirectionalLight;

	ZEngine::TextureHandle m_SwapchainTextureHandle;
	ZEngine::TextureHandle m_SwapchainDepthHandle;
	ZEngine::TextureHandle m_ShadowMapTexture;

	ZEngine::Scope<ZEngine::ModelLoader> m_ModelLoader;
	ZEngine::Ref<ZEngine::ShadowMap> m_ShadowMap;
	ZEngine::Scope<ZEngine::Cubemap> m_Cubemap;
	ZEngine::Scope<ZEngine::RenderGraph> m_RenderGraph;
	ZEngine::Scope<ZEngine::SceneRenderer> m_SceneRenderer;

	ZEngine::PerspectiveCameraController m_CameraController;
	//ZEngine::OrthographicCameraController m_CameraController;
};

class Game : public ZEngine::Application {
public:
	Game() {
		PushLayer(new TestLayer());
		//PushLayer(new Sandbox2D());
;	}

	~Game() {

	}
};

ZEngine::Application* ZEngine::CreateApplication() {
	return new Game();
}
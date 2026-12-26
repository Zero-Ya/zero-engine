#include "Application.h"
#include "Log.h"
#include "Input.h"

#include <GLFW/glfw3.h>

#include "Profiler.h"

namespace ZEngine {

#define BIND_EVENT_FN(x) std::bind(&Application::x, this, std::placeholders::_1)

	Application* Application::s_Instance = nullptr;

	Application::Application() {
		// Important objects initialization
		ZE_CORE_ASSERT(!s_Instance, "Application already exists!");
		s_Instance = this;

		m_Window = Scope<Window>(Window::Create());
		m_Window->SetEventCallback(BIND_EVENT_FN(OnEvent));
		m_GraphicsDevice = GraphicsDevice::Create(m_Window->GetNativeWindow(), m_Window->GetWidth(), m_Window->GetHeight());
		m_GraphicsDevice->Init();

		m_ResourceManager = ResourceManager::Create(m_GraphicsDevice);
		m_BindlessManager = BindlessDescriptorManager::Create(m_GraphicsDevice);
		m_BindlessManager->SetResourceManager(m_ResourceManager); // Mmm

		// ImGui layer
		m_ImGuiLayer = new ImGuiLayer();
		PushOverlay(m_ImGuiLayer);
	}

	Application::~Application() {
		m_GraphicsDevice->WaitIdle();
	}

	void Application::PushLayer(Layer* layer) {
		m_LayerStack.PushLayer(layer);
		layer->OnAttach();
	}

	void Application::PushOverlay(Layer* layer) {
		m_LayerStack.PushOverlay(layer);
		layer->OnAttach();
	}

	void Application::OnEvent(Event& e) {
		EventDispatcher dispatcher(e);
		dispatcher.Dispatch<WindowCloseEvent>(BIND_EVENT_FN(OnWindowClose));
		dispatcher.Dispatch<WindowResizeEvent>(BIND_EVENT_FN(OnWindowResize));

		for (auto it = m_LayerStack.end(); it != m_LayerStack.begin(); ) {
			(*--it)->OnEvent(e);
			if (e.Handled)
				break;
		}
	}

	void Application::Run() {
		while (m_Running) {
			Profiler::Get().BeginFrame();

			PROFILE_SCOPE("Frame Total");

			float time = (float)glfwGetTime();
			Timestep timestep = time - m_LastFrameTime;
			m_LastFrameTime = time;

			m_GraphicsDevice->BeginFrame();

			// Sandbox layers
			for (Layer* layer : m_LayerStack)
				layer->OnUpdate(timestep);

			m_GraphicsDevice->EndFrame();

			m_Window->OnUpdate();
		}
	}

	bool Application::OnWindowClose(WindowCloseEvent& e) {
		m_Running = false;
		return true;
	}

	bool Application::OnWindowResize(WindowResizeEvent& e) {
		m_GraphicsDevice->OnResize(e.GetWidth(), e.GetHeight());
		return true;
	}
}

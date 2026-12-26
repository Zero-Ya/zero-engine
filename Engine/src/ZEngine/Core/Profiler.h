#pragma once

namespace ZEngine {

	class Profiler {
	public:
		static Profiler& Get() {
			static Profiler instance;
			return instance;
		}

        // Call at the very beginning of frame loop
        void BeginFrame() {
            m_PreviousFrameResults = std::move(m_CurrentFrameResults);
            m_CurrentFrameResults.clear();
        }

        void Record(const char* name, double durationMs) {
            m_CurrentFrameResults[name] = durationMs;
        }

        const std::unordered_map<std::string, double>& GetResults() const {
            return m_PreviousFrameResults;
        }

	private:
        std::unordered_map<std::string, double> m_CurrentFrameResults;
        std::unordered_map<std::string, double> m_PreviousFrameResults;

	};

    class Timer {
    public:
        Timer(const char* name) : m_Name(name), m_Stopped(false) {
            m_StartTime = std::chrono::high_resolution_clock::now();
        }

        ~Timer() {
            if (!m_Stopped) Stop();
        }

        void Stop() {
            auto endTime = std::chrono::high_resolution_clock::now();
            std::chrono::duration<double, std::milli> elapsedTime = endTime - m_StartTime;
            Profiler::Get().Record(m_Name, elapsedTime.count());
            m_Stopped = true;
        }

    private:
        const char* m_Name;
        std::chrono::time_point<std::chrono::high_resolution_clock> m_StartTime;
        bool m_Stopped;
    };

    // Macro helper utilities
    #define PROFILE_CONCAT_IMPL(x, y) x##y
    #define PROFILE_CONCAT(x, y) PROFILE_CONCAT_IMPL(x, y)
    
    // Public macros
    #define PROFILE_SCOPE(name) Timer PROFILE_CONCAT(timer_, __LINE__)(name)
    #define PROFILE_FUNCTION() PROFILE_SCOPE(__FUNCTION__)

}
#pragma once

#include "GameEngine/Renderer/GpuTimer.h"

#include <array>
#include <cstdint>

namespace GameEngine
{
	class GAMEENGINE_API OpenGLGpuTimer : public GpuTimer
	{
	public:
		OpenGLGpuTimer();
		~OpenGLGpuTimer();

		void Begin() override;
		void End() override;
		bool GetResult(float& milliseconds) override;
	private:
		// A query is used again only after its result was read
		static constexpr uint32_t QueryCount = 4;

		std::array<uint32_t, QueryCount> m_Queries{};
		std::array<bool, QueryCount> m_Pending{};

		uint32_t m_Current = 0;
		uint32_t m_Oldest = 0;
		bool m_Running = false;
	};
}

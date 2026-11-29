#pragma once

#include "Core.h"

#include <array>
#include <cstdint>
#include <span>

namespace GameEngine
{
	// The last few measurements of one value in milliseconds (frame time, CPU time, GPU time)
	class GAMEENGINE_API FrameStats
	{
	public:
		static constexpr uint32_t Capacity = 240;

		void Add(float milliseconds);
		void Reset();

		uint32_t GetCount() const { return m_Count; }

		float GetLast() const;
		float GetAverage() const;
		float GetMin() const;
		float GetMax() const;

		// Frames per second for the average time
		float GetFPS() const;

		// Samples for a graph, the oldest one is at GetOffset()
		std::span<const float> GetSamples() const { return std::span<const float>(m_Samples.data(), m_Count); }
		uint32_t GetOffset() const { return m_Count < Capacity ? 0 : m_Next; }
	private:
		std::array<float, Capacity> m_Samples{};
		uint32_t m_Next = 0;
		uint32_t m_Count = 0;
	};
}

#include "FrameStats.h"

#include <algorithm>
#include <numeric>

namespace GameEngine
{
	void FrameStats::Add(float milliseconds)
	{
		m_Samples[m_Next] = milliseconds;
		m_Next = (m_Next + 1) % Capacity;

		if (m_Count < Capacity)
			m_Count++;
	}

	void FrameStats::Reset()
	{
		m_Next = 0;
		m_Count = 0;
	}

	float FrameStats::GetLast() const
	{
		if (m_Count == 0)
			return 0.0f;

		return m_Samples[(m_Next + Capacity - 1) % Capacity];
	}

	float FrameStats::GetAverage() const
	{
		if (m_Count == 0)
			return 0.0f;

		const auto samples = GetSamples();
		return std::accumulate(samples.begin(), samples.end(), 0.0f) / (float)m_Count;
	}

	float FrameStats::GetMin() const
	{
		if (m_Count == 0)
			return 0.0f;

		const auto samples = GetSamples();
		return *std::min_element(samples.begin(), samples.end());
	}

	float FrameStats::GetMax() const
	{
		if (m_Count == 0)
			return 0.0f;

		const auto samples = GetSamples();
		return *std::max_element(samples.begin(), samples.end());
	}

	float FrameStats::GetFPS() const
	{
		const float average = GetAverage();
		return average > 0.0f ? 1000.0f / average : 0.0f;
	}
}

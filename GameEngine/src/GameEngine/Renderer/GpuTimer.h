#pragma once

#include "GameEngine/Core/Core.h"

namespace GameEngine
{
	// Measures how long the GPU works between Begin and End. The result comes
	// a few frames later, so the GPU is never waited for. Timers can not be nested.
	class GAMEENGINE_API GpuTimer
	{
	public:
		virtual ~GpuTimer() = default;

		virtual void Begin() = 0;
		virtual void End() = 0;

		// Returns true and sets milliseconds when a new result is ready
		virtual bool GetResult(float& milliseconds) = 0;

		static Ref<GpuTimer> Create();
	};
}

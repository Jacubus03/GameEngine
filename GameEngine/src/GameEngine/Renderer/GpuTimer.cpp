#include "GpuTimer.h"
#include "Renderer.h"
#include "Platform/OpenGL/OpenGLGpuTimer.h"

namespace GameEngine
{
	Ref<GpuTimer> GpuTimer::Create()
	{
		switch (Renderer::GetAPI())
		{
		case RendererAPI::API::None:    GE_LOG_CORE_ASSERT(false, "RendererAPI::None is currently not supported!"); return nullptr;
		case RendererAPI::API::OpenGL:  return std::make_shared<OpenGLGpuTimer>();
		}

		GE_LOG_CORE_ASSERT(false, "Unknown RendererAPI!");
		return nullptr;
	}
}

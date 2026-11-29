#pragma once

#include "RenderCommand.h"
#include "RendererAPI.h"
#include "VertexArray.h"
#include "Shader.h"
#include "Mesh.h"
#include "GameEngine/Scene/Camera/Camera.h"

#include <glm/glm.hpp>

namespace GameEngine
{
	class GAMEENGINE_API Renderer
	{
	public:
		static void Init();

		static void BeginScene(const Ref<Camera>& camera);
		static void EndScene();

		static void Submit(const Ref<Mesh>& mesh, const Ref<Shader>& shader, const glm::mat4& transform = glm::mat4(1.0f));
		static void Submit(const Ref<VertexArray>& vertexArray, const Ref<Shader>& shader, const glm::mat4& transform = glm::mat4(1.0f));

		// Counted from Submit, reset it at the start of every frame
		struct Statistics
		{
			uint32_t DrawCalls = 0;
			uint32_t Vertices = 0;   // only meshes submitted as Mesh are counted
			uint32_t Triangles = 0;
		};

		static void ResetStats();
		static const Statistics& GetStats();

		static inline RendererAPI::API GetAPI() { return RendererAPI::GetAPI(); }
	private:
		struct SceneData
		{
			glm::mat4 ViewProjectionMatrix;
		};

		// 
		static SceneData* m_SceneData;
		static Statistics s_Stats;
	};
}
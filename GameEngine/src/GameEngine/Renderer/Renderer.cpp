#include "Renderer.h"

namespace GameEngine
{
	Renderer::SceneData* Renderer::m_SceneData = new Renderer::SceneData;
	Renderer::Statistics Renderer::s_Stats;

	void Renderer::Init()
	{
		RenderCommand::Init();
	}

	void Renderer::BeginScene(const Ref<Camera>& camera)
	{
		m_SceneData->ViewProjectionMatrix = camera->GetViewProjectionMatrix();
	}

	void Renderer::EndScene()
	{
	}

	void Renderer::ResetStats()
	{
		s_Stats = Statistics();
	}

	const Renderer::Statistics& Renderer::GetStats()
	{
		return s_Stats;
	}

	void Renderer::Submit(const Ref<Mesh>& mesh, const Ref<Shader>& shader, const glm::mat4& transform)
	{
		s_Stats.Vertices += mesh->GetVertexCount();

		Submit(mesh->GetVertexArray(), shader, transform);
	}

	void Renderer::Submit(const Ref<VertexArray>& vertexArray, const Ref<Shader>& shader, const glm::mat4& transform)
	{
		shader->Bind();
		shader->SetMat4("u_ViewProjection", m_SceneData->ViewProjectionMatrix);
		shader->SetMat4("u_Transform", transform);

		vertexArray->Bind();
		RenderCommand::DrawIndexed(vertexArray);

		s_Stats.DrawCalls++;
		s_Stats.Triangles += vertexArray->GetIndexBuffer()->GetCount() / 3;
	}
}
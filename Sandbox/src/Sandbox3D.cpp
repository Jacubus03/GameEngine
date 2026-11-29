#include "Sandbox3D.h"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace
{
    void DrawTimeGraph(const char* name, const GameEngine::FrameStats& stats, bool showFPS)
    {
        if (showFPS)
            ImGui::Text("%s: %.2f ms (%.0f FPS)", name, stats.GetAverage(), stats.GetFPS());
        else
            ImGui::Text("%s: %.2f ms", name, stats.GetAverage());

        ImGui::TextDisabled("min %.2f   max %.2f", stats.GetMin(), stats.GetMax());

        const auto samples = stats.GetSamples();

        ImGui::PushID(name);
        ImGui::PlotLines("##graph", samples.data(), (int)samples.size(), (int)stats.GetOffset(), nullptr, 0.0f, stats.GetMax() * 1.2f, ImVec2(0.0f, 50.0f));
        ImGui::PopID();
    }

    void DrawTransformInspector(GameEngine::Transform& transform)
    {
        // Position
        glm::vec3 position = transform.GetPosition();
        if (ImGui::DragFloat3("Position", &position.x, 0.05f))
            transform.SetPosition(position);

        // Rotation
        glm::vec3 rotation = transform.GetEulerAngles();
        if (ImGui::DragFloat3("Rotation", &rotation.x, 0.5f))
            transform.SetRotation(rotation);

        // Scale
        glm::vec3 scale = transform.GetScale();
        if (ImGui::DragFloat3("Scale", &scale.x, 0.05f))
            transform.SetScale(scale);
    }

    
}

Sandbox3D::Sandbox3D()
    : Layer("Sandbox3D")
{
}

void Sandbox3D::OnAttach()
{
    // Framebuffer
    GameEngine::FramebufferSpecification framebufferSpecification;
    framebufferSpecification.Width = 1280;
    framebufferSpecification.Height = 720;
    m_Framebuffer = GameEngine::Framebuffer::Create(framebufferSpecification);

    m_GpuTimer = GameEngine::GpuTimer::Create();

    // Camera
    m_Camera = GameEngine::Ref<GameEngine::Camera>(new GameEngine::PerspectiveCamera(45.0f, 16.0f / 9.0f, 0.1f, 100.0f));
    m_Camera->transform.SetPosition(glm::vec3(0.0f, 0.0f, 3.0f));
    m_CameraController = GameEngine::Ref<GameEngine::SceneCameraController>(new GameEngine::SceneCameraController(*m_Camera));

    // Shaders
    m_ShaderLibrary.Load("Assets/Shaders/MeshDebug.glsl");
    auto blinnPhongShader = m_ShaderLibrary.Load("Assets/Shaders/BlinnPhong.glsl");

    // Texture
    m_ErrorTexture = GameEngine::Texture2D::Create("Assets/Textures/error_texture.png");

    blinnPhongShader->Bind();
    blinnPhongShader->SetInt("u_Texture", 0);

    // The built game has startup.txt, it opens the scene and plays it
    std::ifstream startupFile("startup.txt");
    std::string startupScene;

    if (startupFile && std::getline(startupFile, startupScene))
    {
        while (!startupScene.empty() && (startupScene.back() == '\r' || startupScene.back() == ' '))
            startupScene.pop_back();

        if (!startupScene.empty())
        {
            m_PlayerMode = true;
            m_Playing = true;
            m_PendingSceneLoad = startupScene;
        }
    }

}

void Sandbox3D::OnDetach()
{
}


void Sandbox3D::OnUpdate(GameEngine::Timestep deltaTime)
{
    const auto cpuStart = std::chrono::steady_clock::now();

    m_FrameTime.Add(deltaTime.GetMilliseconds());

    // Scene is replaced here, not while the panels are drawn
    if (!m_PendingSceneLoad.empty())
    {
        LoadScene(m_PendingSceneLoad);
        m_PendingSceneLoad.clear();
    }

    if (m_PlayRequest == PlayRequest::Start && !m_Playing)
        StartPlay();
    else if (m_PlayRequest == PlayRequest::Stop && m_Playing)
        StopPlay();

    m_PlayRequest = PlayRequest::None;

    // Resize
    const GameEngine::FramebufferSpecification specification = m_Framebuffer->GetSpecification();

    if (m_SceneSize.x > 0.0f && m_SceneSize.y > 0.0f &&
        (specification.Width != (uint32_t)m_SceneSize.x || specification.Height != (uint32_t)m_SceneSize.y))
    {
        m_Framebuffer->Resize((uint32_t)m_SceneSize.x, (uint32_t)m_SceneSize.y);
        m_Camera->SetViewportSize((uint32_t)m_SceneSize.x, (uint32_t)m_SceneSize.y);
    }

    // The game fills the whole window
    if (m_PlayerMode)
    {
        auto& window = GameEngine::Application::Get().GetWindow();
        const glm::vec2 size((float)window.GetWidth(), (float)window.GetHeight());

        if (size.x > 0.0f && size.y > 0.0f && size != m_PlayerViewport)
        {
            m_PlayerViewport = size;
            m_Camera->SetViewportSize(window.GetWidth(), window.GetHeight());
        }

        m_SceneFocused = true;
        GameEngine::Application::Get().GetImGuiLayer().BlockEvents(false);
    }

    // The benchmark ended or was canceled, the scene comes back
    if (m_BenchmarkAppliedCase >= 0 && !m_Benchmark.IsRunning())
        FinishBenchmark(m_Benchmark.IsFinished());

    // Benchmark changes the scene before the frame is drawn
    if (m_BenchmarkStartRequest)
    {
        m_BenchmarkStartRequest = false;
        StartBenchmark();
    }

    if (m_Benchmark.IsRunning() && m_BenchmarkAppliedCase != (int)m_Benchmark.GetCaseIndex())
    {
        ApplyBenchmarkCase(*m_Benchmark.GetCurrentCase());
        m_BenchmarkAppliedCase = (int)m_Benchmark.GetCaseIndex();
    }

    // Update
    if (m_SceneFocused && !m_Benchmark.IsRunning())
        m_CameraController->OnUpdate(deltaTime);

    // Scripts run only in play mode
    if (m_Playing)
        m_Scene.OnUpdate(deltaTime);

    // Render
    m_GpuTimer->Begin();

    if (!m_PlayerMode)
        m_Framebuffer->Bind();

    GameEngine::RenderCommand::SetClearColor(
        glm::vec4(0.1f, 0.1f, 0.1f, 1.0f)
    );

    GameEngine::RenderCommand::Clear();

    GameEngine::Renderer::ResetStats();
    GameEngine::Renderer::BeginScene(m_Camera);

    auto meshShader = m_ShaderLibrary.Get(m_MeshView == 2 ? "BlinnPhong" : "MeshDebug");

    meshShader->Bind();

    if (m_MeshView == 2)
    {
        meshShader->SetFloat3("u_LightPosition", m_Scene.light.Position);
        meshShader->SetFloat3("u_LightColor", m_Scene.light.Color);
        meshShader->SetFloat3("u_CameraPosition", m_Camera->transform.GetGlobalPosition());
        meshShader->SetFloat("u_AmbientStrength", m_Scene.light.AmbientStrength);
    }
    else
    {
        meshShader->SetInt("u_Mode", m_MeshView);
    }

    for (const auto& object : m_Scene.GetObjects())
    {
        if (!object->meshRenderer)
            continue;

        const GameEngine::Material& material = object->meshRenderer->material;

        if (m_MeshView == 2)
        {
            meshShader->SetFloat3("u_Color", material.Color);
            meshShader->SetFloat("u_SpecularStrength", material.SpecularStrength);
            meshShader->SetFloat("u_Shininess", material.Shininess);
            meshShader->SetInt("u_UseTexture", material.UseTexture ? 1 : 0);
        }

        (material.Texture ? material.Texture : m_ErrorTexture)->Bind();

        GameEngine::Renderer::Submit(object->meshRenderer->mesh, meshShader, object->transform.GetGlobalTransformMatrix());
    }

    GameEngine::Renderer::EndScene();

    if (!m_PlayerMode)
        m_Framebuffer->Unbind();

    m_GpuTimer->End();

    float gpuTime = 0.0f;
    const bool hasGpuTime = m_GpuTimer->GetResult(gpuTime);

    if (hasGpuTime)
        m_GpuTime.Add(gpuTime);

    const std::chrono::duration<float, std::milli> cpuTime = std::chrono::steady_clock::now() - cpuStart;
    m_CpuTime.Add(cpuTime.count());

    if (m_Benchmark.IsRunning())
    {
        const auto& stats = GameEngine::Renderer::GetStats();

        BenchmarkSample sample;
        sample.FrameMs = deltaTime.GetMilliseconds();
        sample.CpuMs = cpuTime.count();
        sample.HasGpu = hasGpuTime;
        sample.GpuMs = gpuTime;
        sample.DrawCalls = stats.DrawCalls;
        sample.Triangles = stats.Triangles;

        m_Benchmark.AddFrame(sample);
    }
}

void Sandbox3D::OnImGuiRender()
{
    if (m_PlayerMode)
        return;

    BeginDockspace();
    DrawScenePanel();
    DrawHierarchyPanel();
    DrawInspectorPanel();
    DrawMeshPanel();
    DrawStatsPanel();
    DrawLightPanel();
    m_AssetBrowser.OnImGuiRender();
}

GameEngine::Object* Sandbox3D::AddMeshObject(const std::string& name, const std::string& source, const glm::vec3& position)
{
    GameEngine::Ref<GameEngine::Mesh> mesh = GameEngine::AssetCache::GetMesh(source);

    if (!mesh)
        return nullptr;

    GameEngine::Object& object = m_Scene.CreateObject(name);
    object.transform.SetPosition(position);
    object.meshRenderer = GameEngine::MeshRenderer{ mesh, GameEngine::Material{}, source };

    return &object;
}

void Sandbox3D::HandleAssetDrop(const std::string& path)
{
    const std::filesystem::path file(path);

    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    if (extension == ".obj")
    {
        if (GameEngine::Object* object = AddMeshObject(file.stem().string(), path, GetSpawnPosition()))
            m_SelectedObject = object;
    }
    else if (extension == ".scene")
    {
        if (m_Playing)
            GE_LOG_WARN("Stop the play mode to open a scene");
        else
            m_PendingSceneLoad = path;
    }
    else if (extension == ".cpp")
    {
        const std::string name = file.stem().string();

        if (!m_SelectedObject)
        {
            GE_LOG_WARN("Select an object to add the script");
            return;
        }

        if (!m_SelectedObject->AddScript(GameEngine::ScriptRegistry::Create(name)))
            GE_LOG_WARN("Script {0} is not compiled yet, rebuild the project", name);
    }
    else if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga")
    {
        if (!m_SelectedObject || !m_SelectedObject->meshRenderer)
        {
            GE_LOG_WARN("Select a mesh object to set the texture");
            return;
        }

        GameEngine::Material& material = m_SelectedObject->meshRenderer->material;

        material.Texture = GameEngine::AssetCache::GetTexture(path);
        material.TexturePath = path;
    }
}

void Sandbox3D::AcceptAssetDrop()
{
    if (!ImGui::BeginDragDropTarget())
        return;

    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
    {
        // Applied later, objects can change while the panels are drawn
        const std::string path = (const char*)payload->Data;
        m_PendingActions.push_back([this, path]() { HandleAssetDrop(path); });
    }

    ImGui::EndDragDropTarget();
}

void Sandbox3D::DrawLightPanel()
{
    ImGui::Begin("Light");

    GameEngine::SceneLight& light = m_Scene.light;

    ImGui::DragFloat3("Position", &light.Position.x, 0.05f);
    ImGui::ColorEdit3("Color", &light.Color.x);
    ImGui::SliderFloat("Ambient", &light.AmbientStrength, 0.0f, 1.0f);

    ImGui::End();
}

void Sandbox3D::DrawMaterialInspector(GameEngine::Material& material)
{
    ImGui::Separator();
    ImGui::Text("Material");

    ImGui::ColorEdit3("Color", &material.Color.x);
    ImGui::SliderFloat("Specular", &material.SpecularStrength, 0.0f, 1.0f);
    ImGui::SliderFloat("Shininess", &material.Shininess, 1.0f, 256.0f);
    ImGui::Checkbox("Use texture", &material.UseTexture);

    const std::string label = material.Texture ? std::filesystem::path(material.TexturePath).filename().string() : "Default (drop a texture here)";
    ImGui::Button(label.c_str(), ImVec2(-1.0f, 0.0f));

    AcceptAssetDrop();

    if (material.Texture && ImGui::Button("Reset texture"))
    {
        material.Texture = nullptr;
        material.TexturePath.clear();
    }
}

void Sandbox3D::DrawMeshPanel()
{
    ImGui::Begin("Meshes");

    ImGui::RadioButton("Normals", &m_MeshView, 0);
    ImGui::SameLine();
    ImGui::RadioButton("UV", &m_MeshView, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Lit", &m_MeshView, 2);

    ImGui::Separator();

    ImGui::Text("Loaded: %u meshes, %u textures", GameEngine::AssetCache::GetLoadedMeshCount(), GameEngine::AssetCache::GetLoadedTextureCount());

    ImGui::Separator();

    for (const auto& object : m_Scene.GetObjects())
    {
        if (object->meshRenderer)
        {
            const auto& mesh = object->meshRenderer->mesh;
            ImGui::Text("%s: %u vertices, %u triangles", object->GetName().c_str(), mesh->GetVertexCount(), mesh->GetTriangleCount());
        }
    }

    ImGui::End();
}

void Sandbox3D::DrawStatsPanel()
{
    ImGui::Begin("Stats");

    auto& window = GameEngine::Application::Get().GetWindow();

    bool vsync = window.IsVSync();

    if (ImGui::Checkbox("VSync", &vsync))
        window.SetVSync(vsync);

    ImGui::SameLine();

    if (ImGui::Button("Reset"))
    {
        m_FrameTime.Reset();
        m_CpuTime.Reset();
        m_GpuTime.Reset();
    }

    ImGui::Separator();

    DrawTimeGraph("Frame", m_FrameTime, true);
    DrawTimeGraph("CPU", m_CpuTime, false);
    DrawTimeGraph("GPU", m_GpuTime, false);

    ImGui::Separator();

    const auto& stats = GameEngine::Renderer::GetStats();
    ImGui::Text("Draw calls: %u", stats.DrawCalls);
    ImGui::Text("Vertices: %u", stats.Vertices);
    ImGui::Text("Triangles: %u", stats.Triangles);

    ImGui::Separator();

    if (ImGui::CollapsingHeader("Benchmark"))
    {
        if (m_Benchmark.IsRunning())
        {
            const BenchmarkCase* current = m_Benchmark.GetCurrentCase();

            if (current)
                ImGui::Text("%s x %u", current->Mesh.c_str(), current->Objects);

            ImGui::ProgressBar(m_Benchmark.GetProgress());

            if (ImGui::Button("Cancel"))
                m_Benchmark.Stop();
        }
        else
        {
            ImGui::BeginDisabled(m_Playing);

            if (ImGui::Button("Run benchmark"))
                m_BenchmarkStartRequest = true;

            ImGui::EndDisabled();

            ImGui::TextDisabled("Replaces the scene for a moment, VSync is turned off. Results go to benchmark.csv");
        }

        const auto& results = m_Benchmark.GetResults();

        if (!results.empty() && ImGui::BeginTable("BenchmarkResults", 8, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("Mesh");
            ImGui::TableSetupColumn("Objects");
            ImGui::TableSetupColumn("Frame ms");
            ImGui::TableSetupColumn("FPS");
            ImGui::TableSetupColumn("CPU ms");
            ImGui::TableSetupColumn("GPU ms");
            ImGui::TableSetupColumn("Draws");
            ImGui::TableSetupColumn("Triangles");
            ImGui::TableHeadersRow();

            for (const BenchmarkResult& r : results)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(r.Mesh.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%u", r.Objects);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", r.FrameMs);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", r.GetFPS());
                ImGui::TableNextColumn(); ImGui::Text("%.3f", r.CpuMs);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", r.GpuMs);
                ImGui::TableNextColumn(); ImGui::Text("%u", r.DrawCalls);
                ImGui::TableNextColumn(); ImGui::Text("%u", r.Triangles);
            }

            ImGui::EndTable();
        }

        ImGui::Separator();

        if (ImGui::Button("Run event benchmark"))
        {
            m_EventResults = RunEventBenchmark({ 0, 1, 2, 4, 8, 16, 32, 64 });
            SaveEventCsv("benchmark_events.csv", m_EventResults);
        }

        ImGui::TextDisabled("Cost of one event and of one OnUpdate for a number of layers, saved to benchmark_events.csv");

        if (!m_EventResults.empty() && ImGui::BeginTable("EventResults", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("Layers");
            ImGui::TableSetupColumn("Event ns");
            ImGui::TableSetupColumn("OnUpdate ns");
            ImGui::TableHeadersRow();

            for (const EventBenchmarkResult& r : m_EventResults)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%u", r.Layers);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", r.EventNs);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", r.UpdateNs);
            }

            ImGui::EndTable();
        }
    }

    ImGui::End();
}

void Sandbox3D::DrawScenePanel()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("Scene");
    ImGui::PopStyleVar();

    m_SceneFocused = ImGui::IsWindowFocused();
    m_SceneHovered = ImGui::IsWindowHovered();

    // Right button drag started in the scene keeps working outside of the window
    if (m_SceneHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        m_SceneDragging = true;

        // Right click focuses the window too
        ImGui::SetWindowFocus();
        m_SceneFocused = true;
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
        m_SceneDragging = false;

    GameEngine::Application::Get().GetImGuiLayer().BlockEvents(!m_SceneDragging && (!m_SceneFocused || !m_SceneHovered));

    const ImVec2 size = ImGui::GetContentRegionAvail();
    m_SceneSize = { size.x, size.y };

    const uint64_t textureID = m_Framebuffer->GetColorAttachmentRendererID();
    ImGui::Image((ImTextureID)textureID, size, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));

    AcceptAssetDrop();

    ImGui::End();
}

void Sandbox3D::BeginDockspace()
{
    static bool dockspaceOpen = true;

    ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoDocking;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    windowFlags |= ImGuiWindowFlags_NoTitleBar;
    windowFlags |= ImGuiWindowFlags_NoCollapse;
    windowFlags |= ImGuiWindowFlags_NoResize;
    windowFlags |= ImGuiWindowFlags_NoMove;
    windowFlags |= ImGuiWindowFlags_NoBringToFrontOnFocus;
    windowFlags |= ImGuiWindowFlags_NoNavFocus;

    windowFlags |= ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    ImGui::Begin("Dockspace", &dockspaceOpen, windowFlags);

    ImGui::PopStyleVar(3);

    const ImGuiID dockspaceID = ImGui::GetID("MainDockspace");

    ImGui::DockSpace(
        dockspaceID,
        ImVec2(0.0f, 0.0f),
        ImGuiDockNodeFlags_None
    );

    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("Save Scene", nullptr, false, !m_Playing))
                SaveScene(m_ScenePath);

            if (ImGui::MenuItem("Save Scene As...", nullptr, false, !m_Playing))
                m_OpenSaveAs = true;

            if (ImGui::BeginMenu("Open Scene", !m_Playing))
            {
                std::error_code error;

                for (const auto& entry : std::filesystem::directory_iterator("Assets/Scenes", error))
                {
                    if (entry.path().extension() == ".scene" && ImGui::MenuItem(entry.path().stem().string().c_str()))
                        m_PendingSceneLoad = entry.path().generic_string();
                }

                ImGui::EndMenu();
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Build Game", nullptr, false, !m_Playing))
                BuildGame();

            ImGui::EndMenu();
        }

        if (ImGui::MenuItem(m_Playing ? "Stop" : "Play"))
            m_PlayRequest = m_Playing ? PlayRequest::Stop : PlayRequest::Start;

        if (m_Playing)
            ImGui::TextDisabled("Playing, changes are discarded after Stop");

        ImGui::EndMenuBar();
    }

    if (m_OpenSaveAs)
    {
        ImGui::OpenPopup("Save Scene As");
        m_OpenSaveAs = false;
    }

    if (m_OpenBuildMessage)
    {
        ImGui::OpenPopup("Build");
        m_OpenBuildMessage = false;
    }

    if (ImGui::BeginPopupModal("Build", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted(m_BuildMessage.c_str());

        if (ImGui::Button("OK"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    if (ImGui::BeginPopupModal("Save Scene As", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::InputText("Name", m_SaveAsName, sizeof(m_SaveAsName));

        if (ImGui::Button("Save") && m_SaveAsName[0] != '\0')
        {
            SaveScene(std::string("Assets/Scenes/") + m_SaveAsName + ".scene");
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    ImGui::End();
}

void Sandbox3D::DrawHierarchyPanel()
{
    ImGui::Begin("Hierarchy");

    // Only root objects are drawn here, children are drawn recursively by their parent.
    for (const auto& object : m_Scene.GetObjects())
    {
        if (!object->transform.GetParent())
            DrawObjectNode(*object);
    }

    // Empty area below the tree: click = deselect, drop = unparent, right click = menu.
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x > 1.0f && available.y > 1.0f)
    {
        ImGui::InvisibleButton("##hierarchy_empty_area", available);

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            m_SelectedObject = nullptr;

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("SCENE_OBJECT"))
            {
                GameEngine::Object* dragged = *static_cast<GameEngine::Object* const*>(payload->Data);
                m_PendingActions.push_back([dragged]()
                {
                    dragged->transform.SetParent(nullptr, true);
                });
            }
            ImGui::EndDragDropTarget();
        }

        if (ImGui::BeginPopupContextItem("##hierarchy_context"))
        {
            if (ImGui::MenuItem("Create Empty"))
            {
                m_PendingActions.push_back([this]()
                {
                    m_SelectedObject = &m_Scene.CreateObject("Empty");
                });
            }

            if (ImGui::MenuItem("Create Cube"))
            {
                m_PendingActions.push_back([this]()
                {
                    if (GameEngine::Object* object = AddMeshObject("Cube", "cube", GetSpawnPosition()))
                        m_SelectedObject = object;
                });
            }

            if (ImGui::MenuItem("Create Sphere"))
            {
                m_PendingActions.push_back([this]()
                {
                    if (GameEngine::Object* object = AddMeshObject("Sphere", "sphere", GetSpawnPosition()))
                        m_SelectedObject = object;
                });
            }
            ImGui::EndPopup();
        }
    }

    ImGui::End();

    for (auto& action : m_PendingActions)
        action();
    m_PendingActions.clear();
}

void Sandbox3D::DrawObjectNode(GameEngine::Object& object)
{
    using namespace GameEngine;

    const std::vector<Transform*>& children = object.transform.GetChildren();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

    if (children.empty())
        flags |= ImGuiTreeNodeFlags_Leaf;

    if (m_SelectedObject == &object)
        flags |= ImGuiTreeNodeFlags_Selected;

    const bool open = ImGui::TreeNodeEx(&object, flags, "%s", object.GetName().c_str());

    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        m_SelectedObject = &object;

    if (ImGui::BeginDragDropSource())
    {
        Object* dragged = &object;
        ImGui::SetDragDropPayload("SCENE_OBJECT", &dragged, sizeof(Object*));
        ImGui::TextUnformatted(object.GetName().c_str());
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("SCENE_OBJECT"))
        {
            Object* dragged = *static_cast<Object* const*>(payload->Data);
            Object* newParent = &object;

            m_PendingActions.push_back([dragged, newParent]()
            {
                dragged->transform.SetParent(&newParent->transform, true);
            });
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem())
    {
        Object* target = &object;

        if (ImGui::MenuItem("Add Child"))
        {
            m_PendingActions.push_back([this, target]()
            {
                Object& child = m_Scene.CreateObject("Empty");
                child.transform.SetParent(&target->transform);
                m_SelectedObject = &child;
            });
        }

        if (object.transform.GetParent() && ImGui::MenuItem("Unparent"))
        {
            m_PendingActions.push_back([target]()
            {
                target->transform.SetParent(nullptr, true);
            });
        }

        if (ImGui::MenuItem("Delete"))
        {
            m_PendingActions.push_back([this, target]()
            {
                DestroyObjectRecursive(*target);
            });
        }

        ImGui::EndPopup();
    }

    if (open)
    {
        for (Transform* childTransform : children)
        {
            if (Object* child = m_Scene.FindObject(childTransform))
                DrawObjectNode(*child);
        }

        ImGui::TreePop();
    }
}

void Sandbox3D::DestroyObjectRecursive(GameEngine::Object& object)
{
    const std::vector<GameEngine::Transform*> children = object.transform.GetChildren();

    for (GameEngine::Transform* childTransform : children)
    {
        if (GameEngine::Object* child = m_Scene.FindObject(childTransform))
            DestroyObjectRecursive(*child);
    }

    if (m_SelectedObject == &object) m_SelectedObject = nullptr;

    m_Scene.DestroyObject(object);
}

void Sandbox3D::DrawInspectorPanel()
{
    ImGui::Begin("Inspector");

    if (m_SelectedObject)
    {
        char nameBuffer[128];
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", m_SelectedObject->GetName().c_str());

        if (ImGui::InputText("Name", nameBuffer, sizeof(nameBuffer)))
            m_SelectedObject->SetName(nameBuffer);

        if (GameEngine::Transform* parentTransform = m_SelectedObject->transform.GetParent())
        {
            if (GameEngine::Object* parent = m_Scene.FindObject(parentTransform))
                ImGui::Text("Parent: %s", parent->GetName().c_str());
        }
        else
        {
            ImGui::TextDisabled("Parent: none");
        }

        ImGui::Separator();
        ImGui::Text("Transform (local)");
        DrawTransformInspector(m_SelectedObject->transform);

        if (m_SelectedObject->meshRenderer)
        {
            const auto& mesh = m_SelectedObject->meshRenderer->mesh;

            ImGui::Separator();
            ImGui::Text("Mesh: %u vertices, %u triangles", mesh->GetVertexCount(), mesh->GetTriangleCount());

            DrawMaterialInspector(m_SelectedObject->meshRenderer->material);
        }

        DrawScriptsSection(*m_SelectedObject);
    }
    else
    {
        ImGui::TextDisabled("No object selected");
    }

    ImGui::End();
}

void Sandbox3D::DrawScriptsSection(GameEngine::Object& object)
{
    ImGui::Separator();
    ImGui::Text("Scripts");

    for (const auto& script : object.GetScripts())
    {
        ImGui::PushID(script.get());

        if (ImGui::CollapsingHeader(script->GetName().c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            script->OnImGuiRender();

            GameEngine::Script* target = script.get();
            GameEngine::Object* owner = &object;

            if (ImGui::Button("Remove"))
                m_PendingActions.push_back([owner, target]() { owner->RemoveScript(target); });
        }

        ImGui::PopID();
    }

    if (ImGui::Button("Add Script (or drop a script here)", ImVec2(-1.0f, 0.0f)))
        ImGui::OpenPopup("##add_script");

    AcceptAssetDrop();

    if (ImGui::BeginPopup("##add_script"))
    {
        for (const std::string& name : GameEngine::ScriptRegistry::GetNames())
        {
            if (ImGui::MenuItem(name.c_str()))
            {
                GameEngine::Object* owner = &object;
                m_PendingActions.push_back([owner, name]() { owner->AddScript(GameEngine::ScriptRegistry::Create(name)); });
            }
        }

        ImGui::EndPopup();
    }
}

void Sandbox3D::BuildGame()
{
#ifdef SANDBOX_EXECUTABLE_NAME
    const std::string executable = SANDBOX_EXECUTABLE_NAME;
#else
    const std::string executable = "Sandbox.exe";
#endif

    const std::string scene = GameEngine::SceneSerializer::Serialize(m_Scene, m_Camera.get());

    if (ProjectBuilder::Build("Build", std::filesystem::current_path(), executable, scene, m_BuildMessage))
        GE_LOG_INFO("{0}", m_BuildMessage);
    else
        GE_LOG_ERROR("Build failed: {0}", m_BuildMessage);

    m_OpenBuildMessage = true;
}

void Sandbox3D::StartPlay()
{
    m_PlaySnapshot = GameEngine::SceneSerializer::Serialize(m_Scene, m_Camera.get());

    m_PlaySelectedIndex = -1;
    const auto& objects = m_Scene.GetObjects();

    for (size_t i = 0; i < objects.size(); i++)
    {
        if (objects[i].get() == m_SelectedObject)
            m_PlaySelectedIndex = (int)i;
    }

    m_Playing = true;
}

void Sandbox3D::StopPlay()
{
    m_Playing = false;

    if (!GameEngine::SceneSerializer::Deserialize(m_Scene, m_PlaySnapshot, m_Camera.get()))
    {
        GE_LOG_ERROR("Could not restore the scene after play mode");
        return;
    }

    OnSceneReplaced();

    if (m_PlaySelectedIndex >= 0 && m_PlaySelectedIndex < (int)m_Scene.GetObjects().size())
        m_SelectedObject = m_Scene.GetObjects()[m_PlaySelectedIndex].get();
}

void Sandbox3D::StartBenchmark()
{
    if (m_Benchmark.IsRunning() || m_Playing || m_PlayerMode)
        return;

    m_BenchmarkSnapshot = GameEngine::SceneSerializer::Serialize(m_Scene, m_Camera.get());

    // With VSync every frame would take the same time
    auto& window = GameEngine::Application::Get().GetWindow();
    m_BenchmarkVSync = window.IsVSync();
    window.SetVSync(false);

    m_BenchmarkAppliedCase = -1;
    m_Benchmark.Start();
}

void Sandbox3D::FinishBenchmark(bool completed)
{
    GameEngine::Application::Get().GetWindow().SetVSync(m_BenchmarkVSync);
    m_BenchmarkAppliedCase = -1;

    if (!GameEngine::SceneSerializer::Deserialize(m_Scene, m_BenchmarkSnapshot, m_Camera.get()))
        GE_LOG_ERROR("Could not restore the scene after the benchmark");

    OnSceneReplaced();

    if (!completed)
    {
        GE_LOG_WARN("Benchmark stopped");
        return;
    }

    if (Benchmark::SaveCsv("benchmark.csv", m_Benchmark.GetResults()))
        GE_LOG_INFO("Benchmark finished, results saved to benchmark.csv");
    else
        GE_LOG_ERROR("Could not save benchmark.csv");
}

// Objects in a grid in front of the camera, so all of them are visible
void Sandbox3D::ApplyBenchmarkCase(const BenchmarkCase& benchmarkCase)
{
    GameEngine::Ref<GameEngine::Mesh> mesh = GameEngine::AssetCache::GetMesh(benchmarkCase.Mesh);

    m_Scene.Clear();
    OnSceneReplaced();

    if (!mesh)
    {
        m_Benchmark.Stop();
        return;
    }

    const uint32_t count = benchmarkCase.Objects;
    const uint32_t columns = (uint32_t)std::ceil(std::sqrt(count * 16.0f / 9.0f));
    const uint32_t rows = (count + columns - 1) / columns;
    const float spacing = 1.1f;

    for (uint32_t i = 0; i < count; i++)
    {
        const float x = ((float)(i % columns) - (columns - 1) * 0.5f) * spacing;
        const float y = ((float)(i / columns) - (rows - 1) * 0.5f) * spacing;

        GameEngine::Object& object = m_Scene.CreateObject("Benchmark");
        object.transform.SetPosition(glm::vec3(x, y, 0.0f));
        object.meshRenderer = GameEngine::MeshRenderer{ mesh, GameEngine::Material{}, benchmarkCase.Mesh };
    }

    // The grid has to fit in a 16:9 view with a 45 degree field of view
    const float halfWidth = columns * spacing * 0.5f;
    const float halfHeight = rows * spacing * 0.5f;
    const float tangent = std::tan(glm::radians(22.5f));
    const float distance = std::max(halfHeight / tangent, halfWidth / (tangent * 16.0f / 9.0f)) + 2.0f;

    m_Camera->transform.SetPosition(glm::vec3(0.0f, 0.0f, distance));
    m_Camera->transform.SetRotation(glm::vec3(0.0f));
}

void Sandbox3D::SaveScene(const std::string& path)
{
    if (!GameEngine::SceneSerializer::SaveToFile(m_Scene, path, m_Camera.get()))
    {
        GE_LOG_ERROR("Could not save scene {0}", path);
        return;
    }

    m_ScenePath = path;

#ifdef SANDBOX_SOURCE_ASSETS_DIR
    // Copy to the project too
    const std::filesystem::path target = std::filesystem::path(SANDBOX_SOURCE_ASSETS_DIR) / std::filesystem::path(path).lexically_relative("Assets");

    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    std::filesystem::copy_file(path, target, std::filesystem::copy_options::overwrite_existing, error);
#endif

    GE_LOG_INFO("Scene saved: {0}", path);
}

void Sandbox3D::LoadScene(const std::string& path)
{
    if (!GameEngine::SceneSerializer::LoadFromFile(m_Scene, path, m_Camera.get()))
    {
        GE_LOG_ERROR("Could not load scene {0}", path);
        return;
    }

    m_ScenePath = path;
    OnSceneReplaced();

    GE_LOG_INFO("Scene loaded: {0}", path);
}

// Pointers to the old objects are not valid anymore
void Sandbox3D::OnSceneReplaced()
{
    m_SelectedObject = nullptr;
    m_PendingActions.clear();
}

// In front of the camera
glm::vec3 Sandbox3D::GetSpawnPosition() const
{
    return m_Camera->transform.GetGlobalPosition()
        + m_Camera->transform.GetGlobalRotationQuaternion() * glm::vec3(0.0f, 0.0f, -3.0f);
}

void Sandbox3D::OnEvent(GameEngine::Event& event)
{
    m_CameraController->OnEvent(event);

    GameEngine::EventDispatcher dispatcher(event);
    dispatcher.Dispatch<GameEngine::WindowDropEvent>(GE_BIND_EVENT_FN(Sandbox3D::OnWindowDrop));
}

bool Sandbox3D::OnWindowDrop(GameEngine::WindowDropEvent& event)
{
    m_AssetBrowser.ImportFiles(event.GetPaths());

    return true;
}

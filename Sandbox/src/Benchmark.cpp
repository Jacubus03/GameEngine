#include "Benchmark.h"

#include <GameEngine/Core/LayerStack.h>
#include <GameEngine/Events/ApplicationEvent.h>
#include <GameEngine/Events/MouseEvent.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

Benchmark::Benchmark(std::vector<BenchmarkCase> cases, uint32_t warmupFrames, uint32_t measuredFrames)
    : m_Cases(std::move(cases)), m_WarmupFrames(warmupFrames), m_MeasuredFrames(std::max(measuredFrames, 1u))
{
}

void Benchmark::Start()
{
    m_Results.clear();
    m_CaseIndex = 0;
    m_FrameInCase = 0;
    m_Finished = false;
    m_Running = !m_Cases.empty();

    m_FrameSum = m_CpuSum = m_GpuSum = 0.0;
    m_GpuCount = 0;
    m_FrameMax = 0.0f;
    m_DrawCallSum = m_TriangleSum = 0;
}

void Benchmark::Stop()
{
    m_Running = false;
}

const BenchmarkCase* Benchmark::GetCurrentCase() const
{
    if (!m_Running || m_CaseIndex >= m_Cases.size())
        return nullptr;

    return &m_Cases[m_CaseIndex];
}

float Benchmark::GetProgress() const
{
    if (m_Cases.empty())
        return 0.0f;

    if (m_Finished)
        return 1.0f;

    if (!m_Running)
        return 0.0f;

    const float framesPerCase = (float)(m_WarmupFrames + m_MeasuredFrames);
    return ((float)m_CaseIndex + (float)m_FrameInCase / framesPerCase) / (float)m_Cases.size();
}

void Benchmark::AddFrame(const BenchmarkSample& sample)
{
    if (!m_Running)
        return;

    m_FrameInCase++;

    // Warm up, the scene has just changed
    if (m_FrameInCase <= m_WarmupFrames)
        return;

    m_FrameSum += sample.FrameMs;
    m_CpuSum += sample.CpuMs;
    m_FrameMax = std::max(m_FrameMax, sample.FrameMs);

    if (sample.HasGpu)
    {
        m_GpuSum += sample.GpuMs;
        m_GpuCount++;
    }

    m_DrawCallSum += sample.DrawCalls;
    m_TriangleSum += sample.Triangles;

    if (m_FrameInCase == m_WarmupFrames + m_MeasuredFrames)
        FinishCase();
}

void Benchmark::FinishCase()
{
    const double frames = (double)m_MeasuredFrames;

    BenchmarkResult result;
    result.Mesh = m_Cases[m_CaseIndex].Mesh;
    result.Objects = m_Cases[m_CaseIndex].Objects;
    result.FrameMs = (float)(m_FrameSum / frames);
    result.FrameMaxMs = m_FrameMax;
    result.CpuMs = (float)(m_CpuSum / frames);
    result.GpuMs = m_GpuCount ? (float)(m_GpuSum / m_GpuCount) : 0.0f;
    result.DrawCalls = (uint32_t)(m_DrawCallSum / m_MeasuredFrames);
    result.Triangles = (uint32_t)(m_TriangleSum / m_MeasuredFrames);

    m_Results.push_back(result);

    m_FrameInCase = 0;
    m_FrameSum = m_CpuSum = m_GpuSum = 0.0;
    m_GpuCount = 0;
    m_FrameMax = 0.0f;
    m_DrawCallSum = m_TriangleSum = 0;

    m_CaseIndex++;

    if (m_CaseIndex >= m_Cases.size())
    {
        m_Running = false;
        m_Finished = true;
    }
}

bool Benchmark::SaveCsv(const std::filesystem::path& path, const std::vector<BenchmarkResult>& results)
{
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(3);

    text << "mesh,objects,frame_ms,frame_max_ms,fps,cpu_ms,gpu_ms,draw_calls,triangles\n";

    for (const BenchmarkResult& r : results)
        text << r.Mesh << ',' << r.Objects << ',' << r.FrameMs << ',' << r.FrameMaxMs << ',' << r.GetFPS() << ',' << r.CpuMs << ',' << r.GpuMs << ',' << r.DrawCalls << ',' << r.Triangles << '\n';

    std::ofstream file(path, std::ios::binary);

    if (!file)
        return false;

    file << text.str();
    return (bool)file;
}

namespace
{
    // The counters keep the compiler from removing the calls
    uint64_t s_EventCalls = 0;
    uint64_t s_UpdateCalls = 0;

    class DummyLayer : public GameEngine::Layer
    {
    public:
        DummyLayer() : Layer("Dummy") {}

        void OnUpdate(GameEngine::Timestep) override { s_UpdateCalls++; }

        void OnEvent(GameEngine::Event& event) override
        {
            // Every layer of the engine does this, the event is of another type than the layer wants
            GameEngine::EventDispatcher dispatcher(event);
            dispatcher.Dispatch<GameEngine::WindowCloseEvent>([](GameEngine::WindowCloseEvent&)
            {
                s_EventCalls++;
                return false;
            });
        }
    };

    double ElapsedNs(std::chrono::steady_clock::time_point start)
    {
        return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
    }
}

std::vector<EventBenchmarkResult> RunEventBenchmark(const std::vector<uint32_t>& layerCounts, uint32_t iterations)
{
    std::vector<EventBenchmarkResult> results;

    iterations = std::max(iterations, 1u);

    for (uint32_t count : layerCounts)
    {
        GameEngine::LayerStack stack;

        for (uint32_t i = 0; i < count; i++)
            stack.PushLayer(new DummyLayer());

        EventBenchmarkResult result;
        result.Layers = count;

        // Events go through the layers from the top, like in Application::OnEvent
        auto start = std::chrono::steady_clock::now();

        for (uint32_t i = 0; i < iterations; i++)
        {
            GameEngine::MouseMovedEvent event((float)i, 0.0f);

            for (auto it = stack.end(); it != stack.begin(); )
            {
                (*--it)->OnEvent(event);

                if (event.IsHandled())
                    break;
            }
        }

        result.EventNs = ElapsedNs(start) / iterations;

        start = std::chrono::steady_clock::now();

        for (uint32_t i = 0; i < iterations; i++)
        {
            for (GameEngine::Layer* layer : stack)
                layer->OnUpdate(GameEngine::Timestep(0.016f));
        }

        result.UpdateNs = ElapsedNs(start) / iterations;

        results.push_back(result);
    }

    return results;
}

bool SaveEventCsv(const std::filesystem::path& path, const std::vector<EventBenchmarkResult>& results)
{
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(2);

    text << "layers,event_ns,update_ns\n";

    for (const EventBenchmarkResult& r : results)
        text << r.Layers << ',' << r.EventNs << ',' << r.UpdateNs << '\n';

    std::ofstream file(path, std::ios::binary);

    if (!file)
        return false;

    file << text.str();
    return (bool)file;
}

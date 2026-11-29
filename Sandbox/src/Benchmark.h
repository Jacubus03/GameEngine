#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// One step of the benchmark: the scene has Objects copies of one mesh
struct BenchmarkCase
{
    std::string Mesh;       // "cube", "sphere" or a path to an .obj file
    uint32_t Objects = 0;
};

// What is measured in one frame
struct BenchmarkSample
{
    float FrameMs = 0.0f;
    float CpuMs = 0.0f;
    bool HasGpu = false;    // the GPU time comes a few frames later, so not every frame has it
    float GpuMs = 0.0f;
    uint32_t DrawCalls = 0;
    uint32_t Triangles = 0;
};

struct BenchmarkResult
{
    std::string Mesh;
    uint32_t Objects = 0;
    float FrameMs = 0.0f;       // average
    float FrameMaxMs = 0.0f;    // the slowest frame
    float CpuMs = 0.0f;
    float GpuMs = 0.0f;
    uint32_t DrawCalls = 0;
    uint32_t Triangles = 0;

    float GetFPS() const { return FrameMs > 0.0f ? 1000.0f / FrameMs : 0.0f; }
};

// Goes through the cases one by one. The first frames of every case are skipped (warm up),
// then the next frames are measured. The caller changes the scene when GetCaseIndex changes.
class Benchmark
{
public:
    Benchmark(std::vector<BenchmarkCase> cases, uint32_t warmupFrames = 60, uint32_t measuredFrames = 240);

    void Start();
    void Stop();

    // Call once per frame while the benchmark is running
    void AddFrame(const BenchmarkSample& sample);

    bool IsRunning() const { return m_Running; }
    bool IsFinished() const { return m_Finished; }

    uint32_t GetCaseIndex() const { return m_CaseIndex; }
    const BenchmarkCase* GetCurrentCase() const;

    float GetProgress() const;

    const std::vector<BenchmarkCase>& GetCases() const { return m_Cases; }
    const std::vector<BenchmarkResult>& GetResults() const { return m_Results; }

    static bool SaveCsv(const std::filesystem::path& path, const std::vector<BenchmarkResult>& results);

private:
    void FinishCase();

private:
    std::vector<BenchmarkCase> m_Cases;
    uint32_t m_WarmupFrames;
    uint32_t m_MeasuredFrames;

    std::vector<BenchmarkResult> m_Results;

    bool m_Running = false;
    bool m_Finished = false;
    uint32_t m_CaseIndex = 0;
    uint32_t m_FrameInCase = 0;

    double m_FrameSum = 0.0;
    double m_CpuSum = 0.0;
    double m_GpuSum = 0.0;
    uint32_t m_GpuCount = 0;
    float m_FrameMax = 0.0f;
    uint64_t m_DrawCallSum = 0;
    uint64_t m_TriangleSum = 0;
};

// How much the event system and the layer stack cost
struct EventBenchmarkResult
{
    uint32_t Layers = 0;
    double EventNs = 0.0;   // one event going through all layers, none of them handles it
    double UpdateNs = 0.0;  // calling OnUpdate of all layers once, it is done every frame
};

std::vector<EventBenchmarkResult> RunEventBenchmark(const std::vector<uint32_t>& layerCounts, uint32_t iterations = 200000);

bool SaveEventCsv(const std::filesystem::path& path, const std::vector<EventBenchmarkResult>& results);

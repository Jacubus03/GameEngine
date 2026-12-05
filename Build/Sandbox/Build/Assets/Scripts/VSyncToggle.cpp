#include <GameEngine.h>

#include <imgui.h>

#include <istream>
#include <ostream>

// Turns VSync on and off with a key and prints the FPS to the console
class VSyncToggle : public GameEngine::Script
{
public:
    void OnUpdate(GameEngine::Timestep deltaTime) override
    {
        // The key works once for each press, not every frame
        const bool pressed = GameEngine::Input::IsKeyPressed(Key);

        if (pressed && !m_WasPressed)
        {
            auto& window = GameEngine::Application::Get().GetWindow();
            window.SetVSync(!window.IsVSync());
            GE_LOG_INFO("VSync: {0}", window.IsVSync() ? "ON" : "OFF");

            m_Time = 0.0f;
            m_Frames = 0;
        }

        m_WasPressed = pressed;

        if (!PrintFPS)
            return;

        m_Time += (float)deltaTime;
        m_Frames++;

        if (m_Time >= 1.0f)
        {
            GE_LOG_INFO("FPS: {0:.0f} ({1:.2f} ms), VSync: {2}", m_Frames / m_Time, 1000.0f * m_Time / m_Frames,
                GameEngine::Application::Get().GetWindow().IsVSync() ? "ON" : "OFF");

            m_Time = 0.0f;
            m_Frames = 0;
        }
    }

    void OnImGuiRender() override
    {
        ImGui::DragInt("Key code", &Key, 1.0f, 0, 400);
        ImGui::TextDisabled("86 = V");
        ImGui::Checkbox("Print FPS", &PrintFPS);
    }

    void OnSerialize(std::ostream& out) const override
    {
        out << Key << ' ' << (PrintFPS ? 1 : 0);
    }

    void OnDeserialize(std::istream& in) override
    {
        int printFPS = 1;
        in >> Key >> printFPS;
        PrintFPS = printFPS != 0;
    }

public:
    int Key = GE_KEY_V;
    bool PrintFPS = true;

private:
    bool m_WasPressed = false;
    float m_Time = 0.0f;
    int m_Frames = 0;
};

GE_REGISTER_SCRIPT(VSyncToggle)

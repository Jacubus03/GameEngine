#include "AssetBrowserPanel.h"

#include <GameEngine.h>

#include <imgui.h>

#include <algorithm>
#include <system_error>

namespace
{
    std::string ToString(const std::filesystem::path& path)
    {
        const std::u8string text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    }

    std::filesystem::path ToPath(const std::string& text)
    {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }

    // Adds (1), (2)... when the file already exists
    std::filesystem::path UniquePath(const std::filesystem::path& path)
    {
        if (!std::filesystem::exists(path))
            return path;

        for (int i = 1; ; i++)
        {
            std::filesystem::path name = path.stem();
            name += " (" + std::to_string(i) + ")";
            name += path.extension();

            const std::filesystem::path candidate = path.parent_path() / name;

            if (!std::filesystem::exists(candidate))
                return candidate;
        }
    }
}

AssetBrowserPanel::AssetBrowserPanel(const std::filesystem::path& root, const std::filesystem::path& sourceRoot)
    : m_Root(root), m_SourceRoot(sourceRoot), m_CurrentDirectory(root)
{
}

void AssetBrowserPanel::OnImGuiRender()
{
    ImGui::Begin("Assets");

    if (m_CurrentDirectory != m_Root)
    {
        if (ImGui::Button("Back"))
            m_CurrentDirectory = m_CurrentDirectory.parent_path();

        // Dropping on Back moves a file one folder up
        AcceptMoveDrop(m_CurrentDirectory.parent_path());

        ImGui::SameLine();
    }

    ImGui::TextDisabled("%s", ToString(m_CurrentDirectory).c_str());
    ImGui::Separator();

    std::vector<std::filesystem::directory_entry> entries;
    std::error_code error;

    for (const auto& entry : std::filesystem::directory_iterator(m_CurrentDirectory, error))
        entries.push_back(entry);

    // Folders first
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b)
    {
        if (a.is_directory() != b.is_directory())
            return a.is_directory();

        return a.path().filename() < b.path().filename();
    });

    for (const auto& entry : entries)
    {
        const std::string name = ToString(entry.path().filename());

        ImGui::PushID(name.c_str());

        if (entry.is_directory())
        {
            const std::string label = "[" + name + "]";

            if (ImGui::Selectable(label.c_str(), m_Selected == entry.path(), ImGuiSelectableFlags_AllowDoubleClick))
                m_Selected = entry.path();

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                m_CurrentDirectory = entry.path();

            // A folder can be moved too
            if (ImGui::BeginDragDropSource())
            {
                const std::string path = ToString(entry.path());

                ImGui::SetDragDropPayload("ASSET_MOVE", path.c_str(), path.size() + 1);
                ImGui::TextUnformatted(label.c_str());
                ImGui::EndDragDropSource();
            }

            AcceptMoveDrop(entry.path());

            if (ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Delete"))
                    m_PendingDelete = entry.path();

                ImGui::EndPopup();
            }
        }
        else
        {
            if (ImGui::Selectable(name.c_str(), m_Selected == entry.path()))
                m_Selected = entry.path();

            if (ImGui::BeginDragDropSource())
            {
                const std::string path = ToString(entry.path());

                ImGui::SetDragDropPayload("ASSET_PATH", path.c_str(), path.size() + 1);
                ImGui::TextUnformatted(name.c_str());
                ImGui::EndDragDropSource();
            }

            if (ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Delete"))
                    m_PendingDelete = entry.path();

                ImGui::EndPopup();
            }
        }

        ImGui::PopID();
    }

    if (entries.empty())
        ImGui::TextDisabled("Empty folder");

    ImGui::Separator();
    ImGui::TextDisabled("Drop files on the window to import them here");

    // Delete key removes the selected asset
    if (!m_Selected.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        m_PendingDelete = m_Selected;

    if (!m_PendingDelete.empty())
    {
        DeleteAsset(m_PendingDelete);

        if (m_Selected == m_PendingDelete)
            m_Selected.clear();

        m_PendingDelete.clear();
    }

    if (!m_PendingMoveFrom.empty())
    {
        if (MoveAsset(m_PendingMoveFrom, m_PendingMoveTo) && m_Selected == m_PendingMoveFrom)
            m_Selected.clear();

        m_PendingMoveFrom.clear();
    }

    ImGui::End();
}

bool AssetBrowserPanel::DeleteAsset(const std::filesystem::path& path)
{
    std::error_code error;

    // Only files inside the Assets folder can be deleted
    const std::filesystem::path root = std::filesystem::weakly_canonical(m_Root, error);
    const std::filesystem::path target = std::filesystem::weakly_canonical(path, error);

    const auto relative = target.lexically_relative(root);

    if (error || relative.empty() || relative == "." || *relative.begin() == "..")
    {
        GE_LOG_ERROR("Can not delete {0}", ToString(path));
        return false;
    }

    // A script is also kept in the source folder
    if (!m_SourceRoot.empty() && path.extension() == ".cpp" && path.parent_path().filename() == "Scripts")
        std::filesystem::remove(m_SourceRoot / "Scripts" / path.filename(), error);

    std::filesystem::remove_all(target, error);

    if (error)
    {
        GE_LOG_ERROR("Could not delete {0}: {1}", ToString(path), error.message());
        return false;
    }

    // The folder we were in could be deleted
    if (!std::filesystem::exists(m_CurrentDirectory))
        m_CurrentDirectory = m_Root;

    GE_LOG_INFO("Deleted {0}", ToString(path));
    return true;
}

void AssetBrowserPanel::ImportFiles(const std::vector<std::string>& paths)
{
    for (const std::string& file : paths)
    {
        const std::filesystem::path source = ToPath(file);
        std::error_code error;

        // Scripts always go to the Scripts folder
        if (source.extension() == ".cpp")
        {
            if (!m_SourceRoot.empty())
            {
                std::filesystem::create_directories(m_SourceRoot / "Scripts", error);
                std::filesystem::copy_file(source, m_SourceRoot / "Scripts" / source.filename(), std::filesystem::copy_options::overwrite_existing, error);
            }

            const std::filesystem::path scriptsDirectory = m_Root / "Scripts";
            std::filesystem::create_directories(scriptsDirectory, error);
            std::filesystem::copy_file(source, scriptsDirectory / source.filename(), std::filesystem::copy_options::overwrite_existing, error);

            if (error)
                GE_LOG_ERROR("Could not import {0}: {1}", file, error.message());
            else
                GE_LOG_INFO("Imported script {0}, rebuild the project to use it", ToString(source.filename()));

            m_CurrentDirectory = scriptsDirectory;
            continue;
        }

        const std::filesystem::path destination = UniquePath(m_CurrentDirectory / source.filename());
        std::filesystem::copy(source, destination, std::filesystem::copy_options::recursive, error);

        if (error)
            GE_LOG_ERROR("Could not import {0}: {1}", file, error.message());
        else
            GE_LOG_INFO("Imported {0}", ToString(destination));
    }
}

void AssetBrowserPanel::AcceptMoveDrop(const std::filesystem::path& targetDirectory)
{
    if (!ImGui::BeginDragDropTarget())
        return;

    // Both a file and a folder can be dropped on a folder
    const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH");

    if (!payload)
        payload = ImGui::AcceptDragDropPayload("ASSET_MOVE");

    if (payload)
    {
        m_PendingMoveFrom = ToPath(static_cast<const char*>(payload->Data));
        m_PendingMoveTo = targetDirectory;
    }

    ImGui::EndDragDropTarget();
}

bool AssetBrowserPanel::MoveAsset(const std::filesystem::path& path, const std::filesystem::path& targetDirectory)
{
    std::error_code error;

    const std::filesystem::path root = std::filesystem::weakly_canonical(m_Root, error);
    const std::filesystem::path source = std::filesystem::weakly_canonical(path, error);
    const std::filesystem::path target = std::filesystem::weakly_canonical(targetDirectory, error);

    auto isInside = [&](const std::filesystem::path& p)
    {
        const auto relative = p.lexically_relative(root);
        return !relative.empty() && *relative.begin() != "..";
    };

    // Both places have to be inside Assets and the root can not be moved
    if (error || !isInside(source) || source == root || !isInside(target) || !std::filesystem::is_directory(target, error))
    {
        GE_LOG_ERROR("Can not move {0}", ToString(path));
        return false;
    }

    // Scripts are compiled from the source folder, they stay where they are
    if (source.extension() == ".cpp")
    {
        GE_LOG_WARN("Scripts can not be moved");
        return false;
    }

    // Already there
    if (source.parent_path() == target)
        return false;

    // A folder can not go into itself
    const auto inside = target.lexically_relative(source);

    if (!inside.empty() && *inside.begin() != "..")
    {
        GE_LOG_WARN("Can not move a folder into itself");
        return false;
    }

    const std::filesystem::path destination = UniquePath(target / source.filename());

    std::filesystem::rename(source, destination, error);

    if (error)
    {
        GE_LOG_ERROR("Could not move {0}: {1}", ToString(path), error.message());
        return false;
    }

    GE_LOG_INFO("Moved {0} to {1}", ToString(source.filename()), ToString(target));
    return true;
}

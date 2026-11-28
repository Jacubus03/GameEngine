#pragma once

#include <filesystem>
#include <string>
#include <vector>

class AssetBrowserPanel
{
public:
    // sourceRoot is the Assets folder of the project, scripts are copied there too
    explicit AssetBrowserPanel(const std::filesystem::path& root = "Assets", const std::filesystem::path& sourceRoot = "");

    void OnImGuiRender();

    // Copies files (e.g. dropped on the window) into the current folder
    void ImportFiles(const std::vector<std::string>& paths);

    // Deletes a file or a folder with its content, a script is removed from the source folder too
    bool DeleteAsset(const std::filesystem::path& path);

    // Moves a file or a folder into another folder of Assets
    bool MoveAsset(const std::filesystem::path& path, const std::filesystem::path& targetDirectory);

private:
    void AcceptMoveDrop(const std::filesystem::path& targetDirectory);
    std::filesystem::path m_Root;
    std::filesystem::path m_SourceRoot;
    std::filesystem::path m_CurrentDirectory;
    std::filesystem::path m_Selected;

    // Done after the list is drawn, so the list is not changed while we loop over it
    std::filesystem::path m_PendingDelete;
    std::filesystem::path m_PendingMoveFrom;
    std::filesystem::path m_PendingMoveTo;
};

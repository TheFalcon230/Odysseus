#include "odcpch.h"

#include "ContentBrowserPanel.h"


#include <imgui/imgui.h>

#include <IconsFontAwesome6.h>

namespace Odysseus
{
	extern const std::filesystem::path g_AssetsDirectory = "assets";

	void ContentBrowserPanel::DisplayMeshInfo(const std::string& filePath)
	{
		try {
			auto mesh = Asset::BatchLoader::Load(filePath);
			if (mesh) {
				ImGui::PushID(filePath.c_str());
				float padding = 16.0f;
				float cellSize = 32.0f + padding;

				ODC_CORE_INFO("✓ {0} vertices | {1} indices", mesh->GetVertexCount(), mesh->GetIndexCount());
				ImGui::TextColored(ImColor(0, 255, 0),
					"✓ %u vertices | %u indices",
					mesh->GetVertexCount(), mesh->GetIndexCount());
				ImGui::PopID();
			}
		} catch (...) {
			ImGui::PushID(filePath.c_str());
			float padding = 16.0f;
			float cellSize = 32.0f + padding;

			ImGui::TextColored(ImColor(255, 0, 0),
				"✗ Load failed");
			ImGui::PopID();
		}
	}

	ContentBrowserPanel::ContentBrowserPanel()
		: m_CurrentDirectory(g_AssetsDirectory)
	{
	}

	void ContentBrowserPanel::OnImGuiRender()
	{
		ImGuiIO& io = ImGui::GetIO();
		ImGui::Begin("Content Browser");

		static float padding = 16.0f;
		static float thumbnailSize = 64.0f;
		float cellSize = thumbnailSize + padding;

		ImGui::PushFont(io.Fonts->Fonts[1], thumbnailSize / 4);

		if (m_CurrentDirectory != std::filesystem::path(g_AssetsDirectory))
		{
			if (ImGui::Button(ICON_FA_ARROW_TURN_UP"##_PARENTBUTTON"))
			{
				m_CurrentDirectory = m_CurrentDirectory.parent_path();
			}
		}
		ImGui::PopFont();

		float panelWidth = ImGui::GetContentRegionAvail().x;
		int columnCount = (int)(panelWidth / cellSize);
		if (columnCount < 1)
			columnCount = 1;

		ImGui::Columns(columnCount, 0, false);
		for (auto& p : std::filesystem::directory_iterator(m_CurrentDirectory))
		{
			ImGui::PushFont(io.Fonts->Fonts[1], thumbnailSize);
			const auto& path = p.path();
			auto relativePath = std::filesystem::relative(path, g_AssetsDirectory);
			std::string filenameString = relativePath.filename().string();

			// Detect 3D file extensions for cube icon
			std::string fileExtension = path.extension().string();
			bool is3DFile = fileExtension == ".obj" ||
							fileExtension == ".fbx" ||
							fileExtension == ".stl" ||
							fileExtension == ".3ds";

			const char* icon = p.is_directory() ? ICON_FA_FOLDER : (is3DFile ? ICON_FA_CUBE : ICON_FA_FILE);

			ImGui::Button((std::string(icon) + "##" + filenameString).c_str(), {thumbnailSize, thumbnailSize});
			ImGui::PopFont();

			if(ImGui::BeginDragDropSource())
			{
				const wchar_t* itemPath = relativePath.c_str();
				ImGui::SetDragDropPayload("CONTENT_BROWSER_ITEM", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t), ImGuiCond_Once);
				ImGui::EndDragDropSource();
			}

			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				if (p.is_directory())
				{
					m_CurrentDirectory /= path.filename();
				}
				else
				{
					// Load mesh info for 3D files
					std::string filePath = std::filesystem::absolute(path).string();
					DisplayMeshInfo(filePath);
				}
			}
			ImGui::TextWrapped(filenameString.c_str());

			ImGui::NextColumn();
		}
		ImGui::Columns(1);
		ImGui::End();
	}
}
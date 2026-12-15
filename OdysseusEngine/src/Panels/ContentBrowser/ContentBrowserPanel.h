#pragma once

#include <filesystem>

#include "Odysseus/Asset/3DMesh.h"

namespace Odysseus
{
	class ContentBrowserPanel
	{
	public:
		ContentBrowserPanel();

		void OnImGuiRender();
	private:
		void DisplayMeshInfo(const std::string& filePath);

		std::filesystem::path m_CurrentDirectory;
	};
}
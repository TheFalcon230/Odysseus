#include "odcpch.h"
#include "LoadMeshHelper.h"

namespace Odysseus
{
	namespace Asset
	{
		Ref<I3DMesh> LoadMeshHelper::Load(const std::string& filePath)
		{
			return BatchLoader::Load(filePath);
		}

		bool LoadMeshHelper::IsFormatSupported(const std::string& extension)
		{
			return BatchLoader::IsFormatSupported(extension);
		}
	}
}

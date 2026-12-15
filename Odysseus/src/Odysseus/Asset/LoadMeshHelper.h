#pragma once

#include <string>
#include "3DMesh.h"

namespace Odysseus
{
	namespace Asset
	{
		class LoadMeshHelper
		{
		public:
			static Ref<I3DMesh> Load(const std::string& filePath);
			static bool IsFormatSupported(const std::string& extension);
		};
	}
}

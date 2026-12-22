#include "odcpch.h"
#include "Texture3D.h"

#include "Renderer.h"
#include "Platform/OpenGL/OpenGLTexture3D.h"

namespace Odysseus
{
	Ref<Texture3D> Texture3D::Create(const Texture3DSpecification& specification)
	{
		switch (Renderer::GetAPI())
		{
		case RendererAPI::API::None:
			ODC_CORE_ASSERT(false, "API: None is currently not supported.");
			return nullptr;
			break;
		case RendererAPI::API::OpenGL:
			return CreateRef<OpenGLTexture3D>(specification);
			break;
		default:
			ODC_CORE_ASSERT(false, "Unknown RendererAPI .");
			return nullptr;
			break;
		}
	}
}

#pragma once

#include "RendererAPI.h"

namespace Odysseus
{
	class  RenderCommand
	{
	public:
		ODYSSEUS_API inline static void Init()
		{
			s_RendererAPI->Init();
		}

		ODYSSEUS_API inline static void SetClearColor(const glm::vec4& color)
		{
			s_RendererAPI->SetClearColor(color);
		}
		ODYSSEUS_API inline static void Clear()
		{
			s_RendererAPI->Clear();
		}
		ODYSSEUS_API inline static void SetPolygonOffset(bool enabled, float factor = 0.0f, float units = 0.0f)
		{
			s_RendererAPI->SetPolygonOffset(enabled, factor, units);
		}
		ODYSSEUS_API inline static void SetDepthTest(bool enabled)
		{
			s_RendererAPI->SetDepthTest(enabled);
		}
		ODYSSEUS_API inline static void SetDepthWrite(bool enabled)
		{
			s_RendererAPI->SetDepthWrite(enabled);
		}
		ODYSSEUS_API inline static void SetBlend(bool enabled)
		{
			s_RendererAPI->SetBlend(enabled);
		}

		ODYSSEUS_API inline static void DrawIndexed(const Ref<VertexArray>& vertexArray, uint32_t indexCount = 0)
		{
			s_RendererAPI->DrawIndexed(vertexArray, indexCount);
		}

		ODYSSEUS_API inline static void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
		{
			s_RendererAPI->SetViewport(x, y, width, height);
		}

		ODYSSEUS_API inline static void DispatchCompute(uint32_t x, uint32_t y, uint32_t z) 
		{
			s_RendererAPI->DispatchCompute(x, y, z); 
		}
		ODYSSEUS_API inline static void InsertBarrier(uint32_t bits) 
		{ 
			s_RendererAPI->InsertBarrier(bits); 
		}
		ODYSSEUS_API inline static void DrawIndexedInstanced(const Ref<VertexArray>& va, uint32_t indexCount, uint32_t instanceCount)
		{
			s_RendererAPI->DrawIndexedInstanced(va, indexCount, instanceCount);
		}
	private:
		static RendererAPI* s_RendererAPI;

	};
}
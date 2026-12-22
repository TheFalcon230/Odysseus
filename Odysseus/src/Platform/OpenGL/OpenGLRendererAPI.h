#pragma once
#include "Odysseus/Renderer/RendererAPI.h"

namespace Odysseus
{
	class OpenGLRendererAPI : public RendererAPI
	{
	public:
		virtual void Init() override;
		virtual void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;

		// Inherited via RendererAPI
		virtual void SetClearColor(const glm::vec4& color) override;

		virtual void Clear() override;
		virtual void SetPolygonOffset(bool enabled, float factor = 0.0f, float units = 0.0f) override;
		virtual void SetDepthTest(bool enabled) override;
		virtual void SetDepthWrite(bool enabled) override;
		virtual void SetBlend(bool enabled) override;

		virtual void DispatchCompute(uint32_t x, uint32_t y, uint32_t z) override;
		virtual void InsertBarrier(uint32_t bits) override;


		virtual void DrawIndexed(const Ref<VertexArray>& vertexArray, uint32_t indexCount = 0) override;
		virtual void DrawIndexedInstanced(const Ref<VertexArray>& vertexArray, uint32_t indexCount, uint32_t instanceCount) override;

	};
}
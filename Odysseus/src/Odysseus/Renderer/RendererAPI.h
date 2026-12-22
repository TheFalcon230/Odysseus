#pragma once

#include <glm/glm.hpp>
#include "VertexArray.h"

namespace Odysseus
{
	class RendererAPI
	{
	public:
		enum class API
		{
			None = 0, OpenGL
		};
		enum BarrierBits : uint32_t
		{
			Barrier_ShaderImageAccess = 1 << 0,
			Barrier_ShaderStorage = 1 << 1,
			Barrier_Uniform = 1 << 2,
			Barrier_TextureFetch = 1 << 3,
		};
	public:
		virtual void Init() = 0;
		virtual void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;
		virtual void SetClearColor(const glm::vec4& color) = 0;
		virtual void Clear() = 0;
		virtual void SetPolygonOffset(bool enabled, float factor = 0.0f, float units = 0.0f) = 0;
		virtual void SetDepthTest(bool enabled) = 0;
		virtual void SetDepthWrite(bool enabled) = 0;
		virtual void SetBlend(bool enabled) = 0;
		virtual void DispatchCompute(uint32_t x, uint32_t y, uint32_t z) = 0;
		virtual void DrawIndexedInstanced(const Ref<VertexArray>& vertexArray, uint32_t indexCount, uint32_t instanceCount) = 0;
		virtual void InsertBarrier(uint32_t bits) = 0;

		virtual void DrawIndexed(const Ref<VertexArray>& vertexArray, uint32_t indexCount = 0) = 0;

		inline static API GetAPI() { return s_API; }
	private:
		static API s_API;
	};
}
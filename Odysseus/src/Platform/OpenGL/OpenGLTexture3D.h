#pragma once

#include "Odysseus/Renderer/Texture3D.h"
#include <glad/glad.h>

namespace Odysseus
{
	class OpenGLTexture3D : public Texture3D
	{
	public:
		OpenGLTexture3D(const Texture3DSpecification& specification);
		virtual ~OpenGLTexture3D();

		virtual const Texture3DSpecification& GetSpecification() const override { return m_Specification; }
		virtual uint32_t GetWidth() const override { return m_Specification.Width; }
		virtual uint32_t GetHeight() const override { return m_Specification.Height; }
		virtual uint32_t GetDepth() const override { return m_Specification.Depth; }
		virtual uint32_t GetRendererID() const override { return m_RendererID; }

		virtual void Bind(uint32_t slot = 0) const override;
		virtual void BindImage(uint32_t unit, bool read, bool write, uint32_t mipLevel = 0) const override;
		virtual void Clear() override;
		virtual void ClearRegion(uint32_t x, uint32_t y, uint32_t z, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel = 0) override;
		virtual void SetDataRegion(uint32_t x, uint32_t y, uint32_t z,
			uint32_t width, uint32_t height, uint32_t depth, const void* data) override;
		virtual void GenerateMips() override;

	private:
		Texture3DSpecification m_Specification;
		uint32_t m_RendererID = 0;
		GLenum m_InternalFormat = 0;
		GLenum m_DataFormat = 0;
		GLenum m_DataType = 0;
		bool m_IsInteger = false;
	};
}

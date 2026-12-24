#include "odcpch.h"
#include "OpenGLTexture3D.h"

#include <algorithm>

namespace Odysseus
{
	namespace Utils
	{
		struct Texture3DFormatInfo
		{
			GLenum InternalFormat = 0;
			GLenum DataFormat = 0;
			GLenum DataType = 0;
			bool IsInteger = false;
		};

		static Texture3DFormatInfo GetFormatInfo(ImageFormat format)
		{
			switch (format)
			{
			case ImageFormat::R8:       return { GL_R8,      GL_RED,          GL_UNSIGNED_BYTE, false };
			case ImageFormat::RGBA8:    return { GL_RGBA8,   GL_RGBA,         GL_UNSIGNED_BYTE, false };
			case ImageFormat::RGBA16F:  return { GL_RGBA16F, GL_RGBA,         GL_FLOAT,         false };
			case ImageFormat::RGBA32F:  return { GL_RGBA32F, GL_RGBA,         GL_FLOAT,         false };
			case ImageFormat::R32UI:    return { GL_R32UI,   GL_RED_INTEGER,  GL_UNSIGNED_INT,  true  };
			}

			ODC_CORE_ASSERT(false, "Unsupported ImageFormat for Texture3D!");
			return {};
		}
	}

	OpenGLTexture3D::OpenGLTexture3D(const Texture3DSpecification& specification)
		: m_Specification(specification)
	{
		const Utils::Texture3DFormatInfo info = Utils::GetFormatInfo(specification.Format);
		m_InternalFormat = info.InternalFormat;
		m_DataFormat = info.DataFormat;
		m_DataType = info.DataType;
		m_IsInteger = info.IsInteger;

		ODC_CORE_ASSERT(specification.Width > 0 && specification.Height > 0 && specification.Depth > 0, "Texture3D size must be > 0");

		const uint32_t maxDimension = std::max({ specification.Width, specification.Height, specification.Depth });
		uint32_t maxLevels = 1;
		for (uint32_t size = maxDimension; size > 1; size >>= 1)
			++maxLevels;
		m_Specification.MipLevels = std::clamp(specification.MipLevels, 1u, maxLevels);

		if (m_IsInteger)
		{
			m_Specification.Linear = false;
			m_Specification.MipLevels = 1;
		}

		glCreateTextures(GL_TEXTURE_3D, 1, &m_RendererID);
		glTextureStorage3D(m_RendererID, m_Specification.MipLevels, m_InternalFormat,
			m_Specification.Width, m_Specification.Height, m_Specification.Depth);

		const bool hasMips = m_Specification.MipLevels > 1;
		GLenum minFilter = GL_NEAREST;
		GLenum magFilter = GL_NEAREST;
		if (m_Specification.Linear)
		{
			magFilter = GL_LINEAR;
			minFilter = hasMips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
		}
		else if (hasMips)
		{
			minFilter = GL_NEAREST_MIPMAP_NEAREST;
		}

		const GLenum wrap = m_Specification.Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
		glTextureParameteri(m_RendererID, GL_TEXTURE_MIN_FILTER, minFilter);
		glTextureParameteri(m_RendererID, GL_TEXTURE_MAG_FILTER, magFilter);
		glTextureParameteri(m_RendererID, GL_TEXTURE_WRAP_S, wrap);
		glTextureParameteri(m_RendererID, GL_TEXTURE_WRAP_T, wrap);
		glTextureParameteri(m_RendererID, GL_TEXTURE_WRAP_R, wrap);
		Clear();
	}

	OpenGLTexture3D::~OpenGLTexture3D()
	{
		glDeleteTextures(1, &m_RendererID);
	}

	void OpenGLTexture3D::Bind(uint32_t slot) const
	{
		glBindTextureUnit(slot, m_RendererID);
	}

	void OpenGLTexture3D::BindImage(uint32_t unit, bool read, bool write, uint32_t mipLevel) const
	{
		ODC_CORE_ASSERT(read || write, "BindImage needs read and/or write access");
		ODC_CORE_ASSERT(mipLevel < m_Specification.MipLevels, "Mip level out of range");

		GLenum access = GL_READ_WRITE;
		if (read && !write) access = GL_READ_ONLY;
		else if (!read && write) access = GL_WRITE_ONLY;
		glBindImageTexture(unit, m_RendererID, static_cast<GLint>(mipLevel), GL_TRUE, 0, access, m_InternalFormat);
	}

	void OpenGLTexture3D::Clear()
	{
		for (uint32_t level = 0; level < m_Specification.MipLevels; ++level)
			glClearTexImage(m_RendererID, static_cast<GLint>(level), m_DataFormat, m_DataType, nullptr);
	}

	void OpenGLTexture3D::ClearRegion(uint32_t x, uint32_t y, uint32_t z, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel)
	{
		if (width == 0 || height == 0 || depth == 0) return;
		ODC_CORE_ASSERT(mipLevel < m_Specification.MipLevels, "Texture3D clear mip level is out of range");
		const uint32_t mipWidth = std::max(1u, m_Specification.Width >> mipLevel);
		const uint32_t mipHeight = std::max(1u, m_Specification.Height >> mipLevel);
		const uint32_t mipDepth = std::max(1u, m_Specification.Depth >> mipLevel);
		ODC_CORE_ASSERT(x <= mipWidth && width <= mipWidth - x
			&& y <= mipHeight && height <= mipHeight - y
			&& z <= mipDepth && depth <= mipDepth - z,
			"Texture3D clear region is out of bounds");
		glClearTexSubImage(m_RendererID, static_cast<GLint>(mipLevel), static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLint>(z),
			static_cast<GLsizei>(width), static_cast<GLsizei>(height), static_cast<GLsizei>(depth),
			m_DataFormat, m_DataType, nullptr);
	}

	void OpenGLTexture3D::SetDataRegion(uint32_t x, uint32_t y, uint32_t z,
		uint32_t width, uint32_t height, uint32_t depth, const void* data)
	{
		if (width == 0 || height == 0 || depth == 0) return;
		ODC_CORE_ASSERT(data != nullptr, "Texture3D upload data must not be null");
		ODC_CORE_ASSERT(x <= m_Specification.Width && width <= m_Specification.Width - x
			&& y <= m_Specification.Height && height <= m_Specification.Height - y
			&& z <= m_Specification.Depth && depth <= m_Specification.Depth - z,
			"Texture3D upload region is out of bounds");
		// R8 uploads may have rows that are not four-byte aligned. Preserve the
		// caller's unpack alignment and force tightly-packed rows for this upload.
		GLint previousUnpackAlignment = 4;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTextureSubImage3D(m_RendererID, 0, static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLint>(z),
			static_cast<GLsizei>(width), static_cast<GLsizei>(height), static_cast<GLsizei>(depth),
			m_DataFormat, m_DataType, data);
		glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
	}

	void OpenGLTexture3D::GenerateMips()
	{
		if (m_IsInteger || m_Specification.MipLevels <= 1) return;
		glGenerateTextureMipmap(m_RendererID);
	}
}

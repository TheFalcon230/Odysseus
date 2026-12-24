#pragma once

#include <string>
#include "Odysseus/Core/Core.h"
#include "Odysseus/Renderer/Texture.h" // ImageFormat

namespace Odysseus
{
	struct Texture3DSpecification
	{
		uint32_t Width = 1;
		uint32_t Height = 1;
		uint32_t Depth = 1;
		ImageFormat Format = ImageFormat::RGBA8;
		uint32_t MipLevels = 1;  // 1 = no mip chain
		bool Linear = true;      // Forced to nearest for integer formats (R32UI)
		bool Repeat = true;      // GL_REPEAT (toroidal scrolling) vs GL_CLAMP_TO_EDGE
	};

	class ODYSSEUS_API Texture3D
	{
	public:
		virtual ~Texture3D() = default;

		virtual const Texture3DSpecification& GetSpecification() const = 0;
		virtual uint32_t GetWidth() const = 0;
		virtual uint32_t GetHeight() const = 0;
		virtual uint32_t GetDepth() const = 0;
		virtual uint32_t GetRendererID() const = 0;

		/// <summary>Bind as a sampled texture (sampler3D) on a texture unit.</summary>
		virtual void Bind(uint32_t slot = 0) const = 0;

		/// <summary>Bind the whole volume as an image for image load/store.</summary>
		virtual void BindImage(uint32_t unit, bool read, bool write, uint32_t mipLevel = 0) const = 0;

		/// <summary>Clear every mip level to zero.</summary>
		virtual void Clear() = 0;
		/// <summary>Clear a bounded region at the selected mip level (coordinates are in that mip's texel space).</summary>
		virtual void ClearRegion(uint32_t x, uint32_t y, uint32_t z, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel = 0) = 0;

		/// <summary>
		/// Upload tightly-packed texels to a bounded region of mip level zero.
		/// The source format/type are determined by the texture's ImageFormat.
		/// </summary>
		virtual void SetDataRegion(uint32_t x, uint32_t y, uint32_t z,
			uint32_t width, uint32_t height, uint32_t depth, const void* data) = 0;

		/// <summary>Rebuild the mip chain from level 0 (no-op for integer formats).</summary>
		virtual void GenerateMips() = 0;

		static Ref<Texture3D> Create(const Texture3DSpecification& specification);
	};
}

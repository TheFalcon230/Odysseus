#pragma once

#include <cstdint>
#include <string>
#include "Odysseus/Core/Core.h"

namespace Odysseus
{
	enum class ImageFormat
	{
		None = 0,
		R8,
		RGB8,
		RGBA8,
		RGBA16F,
		RGBA32F,
		R32UI
	};

	struct TextureSpecification
	{
		uint32_t Width = 1;
		uint32_t Height = 1;
		ImageFormat Format = ImageFormat::RGBA8;
		bool GenerateMips = true;
	};

	class Texture
	{
	public:
		virtual ~Texture() = default;

		virtual const TextureSpecification& GetSpecification() const = 0;

		virtual uint32_t GetWidth() const = 0;
		virtual uint32_t GetHeight() const = 0;
		virtual uint32_t GetRendererID() const = 0;

		virtual const std::string& GetPath() const = 0;

		virtual void SetData(void* data, uint32_t size) = 0;

		uint64_t GetContentRevision() const { return m_ContentRevision; }
		void MarkContentDirty() { ++m_ContentRevision; }

		virtual void Bind(uint32_t slot = 0) const = 0;

		virtual bool IsLoaded() const = 0;

		virtual bool operator== (const Texture& other) const = 0;

	protected:
		void NotifyContentChanged() { ++m_ContentRevision; }

	private:
		uint64_t m_ContentRevision = 1;
	};

	class ODYSSEUS_API Texture2D : public Texture
	{
	public:
		static Ref<Texture2D> Create(const TextureSpecification& specification);
		static Ref<Texture2D> Create(const std::string& path);


	};
}
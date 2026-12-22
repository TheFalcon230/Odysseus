#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include "Odysseus/Math/Math.h"
#include "Odysseus/Renderer/Texture.h"
#include "Odysseus/Renderer/VertexArray.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/mesh.h>
#include <assimp/scene.h>

struct aiScene;

namespace Odysseus
{
	namespace Asset
	{
		enum class MeshFormat : uint32_t
		{
			Undefined = 0,
			DirectX = 1,
			OpenGL = 2,
			Vulkan = 3
		};

		struct VertexPosition
		{
			glm::vec3 pos;
			glm::vec2 texCoord;
			glm::vec3 normal;
			glm::vec3 tangent;
			glm::vec3 bitangent;
			glm::vec4 color;
		};

		struct MeshData
		{
			std::vector<VertexPosition> vertices;
			std::vector<uint32_t> indices;
			MeshFormat format = MeshFormat::Undefined;
		};

		struct LocalBounds
		{
			glm::vec3 Min = glm::vec3(0.0f);
			glm::vec3 Max = glm::vec3(0.0f);
		};

		class ODYSSEUS_API I3DMesh
		{
		public:
			virtual ~I3DMesh() = default;

			virtual const std::string& GetFilePath() const = 0;
			virtual uint32_t GetVertexCount() const = 0;
			virtual uint32_t GetIndexCount() const = 0;
			virtual MeshFormat GetFormat() const = 0;
			virtual const MeshData& GetMeshData() const = 0;
			const LocalBounds& GetLocalBounds() const;
			uint64_t GetRevision() const { return m_Revision; }
			void MarkDirty() { ++m_Revision; }

		protected:
			I3DMesh(const std::string& filePath);
			void RecalculateLocalBounds(const MeshData& meshData);

			std::string m_FilePath;
			LocalBounds m_LocalBounds;
			uint64_t m_Revision = 1;
		};

		class ODYSSEUS_API DXMesh : public I3DMesh
		{
		public:
			DXMesh(const std::string& filePath);
			virtual ~DXMesh();

			virtual const std::string& GetFilePath() const override;
			virtual uint32_t GetVertexCount() const override;
			virtual uint32_t GetIndexCount() const override;
			virtual MeshFormat GetFormat() const override;
			virtual const MeshData& GetMeshData() const override;

		protected:
			friend class BatchLoader;
			bool ParseMesh(const aiScene* scene);

			MeshData m_MeshData;
		};

		class ODYSSEUS_API GLMesh : public I3DMesh
		{
		public:
			GLMesh(const std::string& filePath);
			virtual ~GLMesh();

			virtual const std::string& GetFilePath() const override;
			virtual uint32_t GetVertexCount() const override;
			virtual uint32_t GetIndexCount() const override;
			virtual MeshFormat GetFormat() const override;
			virtual const MeshData& GetMeshData() const override;

		protected:
			void ParseMesh(const aiScene* scene);

			MeshData m_MeshData;
		};

		class ODYSSEUS_API VulkanMesh : public I3DMesh
		{
		public:
			VulkanMesh(const std::string& filePath);
			virtual ~VulkanMesh();

			virtual const std::string& GetFilePath() const override;
			virtual uint32_t GetVertexCount() const override;
			virtual uint32_t GetIndexCount() const override;
			virtual MeshFormat GetFormat() const override;
			virtual const MeshData& GetMeshData() const override;

		protected:
			void ParseMesh(const aiScene* scene);

			MeshData m_MeshData;
		};

		class ODYSSEUS_API BatchLoader
		{
		public:
			static Ref<I3DMesh> Load(const std::string& filePath);
			static bool IsFormatSupported(const std::string& extension);

		private:
			BatchLoader();
			virtual ~BatchLoader();

			bool ImportMeshes(const std::string& filePath, std::vector<Ref<I3DMesh>>& meshes);

			Assimp::Importer m_Importer;
		};
	}
	}

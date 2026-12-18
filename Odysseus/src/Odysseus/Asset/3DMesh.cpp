#include "odcpch.h"
#include "3DMesh.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/mesh.h>
#include <assimp/scene.h>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <limits>
#include "Odysseus/Core/Log.h"

namespace Odysseus
{
	namespace Asset
	{
		using Assimp::Importer;

		I3DMesh::I3DMesh(const std::string& filePath)
			: m_FilePath(filePath)
		{
		}

		const std::string& I3DMesh::GetFilePath() const
		{
			return m_FilePath;
		}

		const LocalBounds& I3DMesh::GetLocalBounds() const
		{
			return m_LocalBounds;
		}

		void I3DMesh::RecalculateLocalBounds(const MeshData& meshData)
		{
			if (meshData.vertices.empty())
			{
				m_LocalBounds = LocalBounds{};
				return;
			}

			m_LocalBounds.Min = meshData.vertices.front().pos;
			m_LocalBounds.Max = meshData.vertices.front().pos;
			for (const VertexPosition& vertex : meshData.vertices)
			{
				m_LocalBounds.Min = glm::min(m_LocalBounds.Min, vertex.pos);
				m_LocalBounds.Max = glm::max(m_LocalBounds.Max, vertex.pos);
			}
		}

		DXMesh::DXMesh(const std::string& filePath)
			: I3DMesh(filePath)
		{
			m_MeshData.format = MeshFormat::DirectX;
		}

		DXMesh::~DXMesh()
		{
		}

		const std::string& DXMesh::GetFilePath() const
		{
			return I3DMesh::GetFilePath();
		}

		uint32_t DXMesh::GetVertexCount() const
		{
			return static_cast<uint32_t>(m_MeshData.vertices.size());
		}

		uint32_t DXMesh::GetIndexCount() const
		{
			return static_cast<uint32_t>(m_MeshData.indices.size());
		}

		MeshFormat DXMesh::GetFormat() const
		{
			return MeshFormat::DirectX;
		}

		const MeshData& DXMesh::GetMeshData() const
		{
			return m_MeshData;
		}

		bool DXMesh::ParseMesh(const aiScene* scene)
		{
			if (!scene || scene->mNumMeshes == 0 || !scene->mMeshes)
				return false;

			for (uint32_t meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex)
			{
				const aiMesh* mesh = scene->mMeshes[meshIndex];
				if (!mesh || !mesh->HasPositions())
					return false;

				const size_t maxVertexCount = std::numeric_limits<uint32_t>::max();
				if (m_MeshData.vertices.size() > maxVertexCount - mesh->mNumVertices)
					return false;

				const uint32_t vertexOffset = static_cast<uint32_t>(m_MeshData.vertices.size());
				m_MeshData.vertices.reserve(m_MeshData.vertices.size() + mesh->mNumVertices);
				for (uint32_t vertexIndex = 0; vertexIndex < mesh->mNumVertices; ++vertexIndex)
				{
					const aiVector3D& position = mesh->mVertices[vertexIndex];
					VertexPosition vertex{};
					vertex.pos = glm::vec3(position.x, position.y, position.z);
					vertex.texCoord = glm::vec2(0.0f);
					if (mesh->HasTextureCoords(0))
					{
						const aiVector3D& texCoord = mesh->mTextureCoords[0][vertexIndex];
						vertex.texCoord = glm::vec2(texCoord.x, texCoord.y);
					}

					vertex.normal = glm::vec3(0.0f);
					if (mesh->HasNormals())
					{
						const aiVector3D& normal = mesh->mNormals[vertexIndex];
						vertex.normal = glm::vec3(normal.x, normal.y, normal.z);
					}

					vertex.tangent = glm::vec3(0.0f);
					vertex.bitangent = glm::vec3(0.0f);
					if (mesh->HasTangentsAndBitangents())
					{
						const aiVector3D& tangent = mesh->mTangents[vertexIndex];
						const aiVector3D& bitangent = mesh->mBitangents[vertexIndex];
						vertex.tangent = glm::vec3(tangent.x, tangent.y, tangent.z);
						vertex.bitangent = glm::vec3(bitangent.x, bitangent.y, bitangent.z);
					}

					vertex.color = glm::vec4(1.0f);
					if (mesh->HasVertexColors(0))
					{
						const aiColor4D& color = mesh->mColors[0][vertexIndex];
						vertex.color = glm::vec4(color.r, color.g, color.b, color.a);
					}

					m_MeshData.vertices.emplace_back(vertex);
				}

				for (uint32_t faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex)
				{
					const aiFace& face = mesh->mFaces[faceIndex];
					if (face.mNumIndices != 3)
						return false;

					for (uint32_t index = 0; index < face.mNumIndices; ++index)
					{
						if (face.mIndices[index] >= mesh->mNumVertices)
							return false;
						m_MeshData.indices.emplace_back(vertexOffset + face.mIndices[index]);
					}
				}
			}

			const bool parsed = !m_MeshData.vertices.empty() && !m_MeshData.indices.empty();
			if (parsed)
				RecalculateLocalBounds(m_MeshData);
			return parsed;
		}

		GLMesh::GLMesh(const std::string& filePath)
			: I3DMesh(filePath)
		{
			m_MeshData.format = MeshFormat::OpenGL;
		}

		GLMesh::~GLMesh()
		{
		}

		const std::string& GLMesh::GetFilePath() const
		{
			return I3DMesh::GetFilePath();
		}

		uint32_t GLMesh::GetVertexCount() const
		{
			return m_MeshData.vertices.size();
		}

		uint32_t GLMesh::GetIndexCount() const
		{
			return m_MeshData.indices.size();
		}

		MeshFormat GLMesh::GetFormat() const
		{
			return MeshFormat::OpenGL;
		}

		const MeshData& GLMesh::GetMeshData() const
		{
			return m_MeshData;
		}

		VulkanMesh::VulkanMesh(const std::string& filePath)
			: I3DMesh(filePath)
		{
			m_MeshData.format = MeshFormat::Vulkan;
		}

		VulkanMesh::~VulkanMesh()
		{
		}

		const std::string& VulkanMesh::GetFilePath() const
		{
			return I3DMesh::GetFilePath();
		}

		uint32_t VulkanMesh::GetVertexCount() const
		{
			return m_MeshData.vertices.size();
		}

		uint32_t VulkanMesh::GetIndexCount() const
		{
			return m_MeshData.indices.size();
		}

		MeshFormat VulkanMesh::GetFormat() const
		{
			return MeshFormat::Vulkan;
		}

		const MeshData& VulkanMesh::GetMeshData() const
		{
			return m_MeshData;
		}

		BatchLoader::BatchLoader()
		{
		}

		BatchLoader::~BatchLoader()
		{
		}

		bool BatchLoader::IsFormatSupported(const std::string& extension)
		{
			if (extension.empty())
				return false;

			std::string ext = extension.front() == '.' ? extension : "." + extension;
			Importer importer;
			return importer.IsExtensionSupported(ext);
		}

		Ref<I3DMesh> BatchLoader::Load(const std::string& filePath)
		{
			if (!std::filesystem::is_regular_file(filePath))
			{
				ODC_CORE_WARN("3D mesh file not found: {0}", filePath);
				return nullptr;
			}

			std::vector<Ref<I3DMesh>> meshes;
			BatchLoader loader;
			if (!loader.ImportMeshes(filePath, meshes) || meshes.empty())
				return nullptr;

			ODC_CORE_TRACE("Successfully loaded mesh from {0}", filePath);
			return meshes.front();
		}

		bool BatchLoader::ImportMeshes(const std::string& filePath, std::vector<Ref<I3DMesh>>& meshes)
		{
			const unsigned int importFlags = aiProcess_Triangulate
				| aiProcess_GenSmoothNormals
				| aiProcess_CalcTangentSpace
				| aiProcess_JoinIdenticalVertices
				| aiProcess_PreTransformVertices
				| aiProcess_ConvertToLeftHanded;
			const aiScene* scene = m_Importer.ReadFile(filePath, importFlags);
			if (!scene)
			{
				ODC_CORE_WARN("Failed to import mesh '{0}': {1}", filePath, m_Importer.GetErrorString());
				return false;
			}

			auto mesh = CreateRef<DXMesh>(filePath);
			if (!mesh->ParseMesh(scene))
			{
				ODC_CORE_WARN("Imported file contains no usable triangle mesh: {0}", filePath);
				return false;
			}

			meshes.emplace_back(std::move(mesh));
			return true;
		}
	}
}

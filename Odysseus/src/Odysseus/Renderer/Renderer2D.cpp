#include "odcpch.h"
#include "Odysseus/Renderer/Renderer2D.h"

#include "Odysseus/Renderer/VertexArray.h"
#include "Odysseus/Renderer/Shader.h"
#include "Odysseus/Renderer/UniformBuffer.h"
#include "Odysseus/Renderer/RenderCommand.h"
#include "Odysseus/Renderer/Framebuffer.h"

#include "Odysseus/Scene/Components.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>

namespace Odysseus
{
	struct QuadVertex
	{
		glm::vec3 Position;
		glm::vec4 Color;
		glm::vec2 TexCoord;
		float TexIndex;
		float TilingFactor;
		glm::vec3 Normal;
		float Roughness;
		float Metallic;
		float AO;
		glm::vec3 Tangent;
		glm::vec3 Bitangent;

		// Editor only
		int EntityID;
	};

	struct SphereVertex
	{
		glm::vec3 Position;
		glm::vec4 Color;
		glm::vec2 TexCoord;
		float TexIndex;
		float TilingFactor;
		glm::vec3 Normal;
		float Roughness;
		float Metallic;
		float AO;
		glm::vec3 Tangent;
		glm::vec3 Bitangent;

		// Editor only
		int EntityID;
	};
	struct CubeVertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec4 Color;
		glm::vec2 TexCoord;
		float TexIndex;
		float TilingFactor;

		// Editor only
		int EntityID;
	};

	struct MeshVertex
	{
		glm::vec3 Position;
		glm::vec4 Color;
		glm::vec2 TexCoord;
		float TexIndex;
		float TilingFactor;
		glm::vec3 Normal;
		float Roughness;
		float Metallic;
		float AO;
		int EntityID;
		glm::vec3 Tangent;
		glm::vec3 Bitangent;
	};

	struct Renderer2DData
	{
		static const uint32_t MaxQuadsPerDrawCall = 2000;
		static const uint32_t MaxVerticesPerDrawCall = MaxQuadsPerDrawCall * 4;
		static const uint32_t MaxIndices = MaxQuadsPerDrawCall * 6;
		static const uint32_t MaxTextureSlot = 32;
		static const uint32_t MaxLights = 16;

		static const int resolution = 16;

		Ref<VertexArray> quadVertexArray;
		Ref<VertexArray> SphereVertexArray;
		Ref<VertexBuffer> vertexBuffer, sphereVertexBuffer;
		Ref<Shader> unlitShader;
		Ref<Shader> PBRShader, ShadowShader;
		Ref<Framebuffer> ShadowFramebuffer;
		Ref<Texture2D> defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture;

		Ref<UniformBuffer> m_CameraBuffer, m_LightBuffer, m_MaterialBuffer, m_ModelBuffer;
		Ref<UniformBuffer> m_ShadowCameraBuffer, m_ShadowModelBuffer, m_ShadowDataBuffer;

		uint32_t QuadIndexCount = 0;
		uint32_t SphereIndexCount = 0;
		QuadVertex* QuadVertexBufferBase = nullptr;
		QuadVertex* QuadVertexBufferPtr = nullptr;

		SphereVertex* SphereVertexBufferBase = nullptr;
		SphereVertex* SphereVertexBufferPtr = nullptr;

		CubeVertex* CubeVertexBufferBase = nullptr;
		CubeVertex* CubeVertexBufferPtr = nullptr;

		std::array<Ref<Texture2D>, MaxTextureSlot> TextureSlots;
		Ref<Texture2D> NormalMapSlot;
		Ref<Texture2D> ORMMapSlot;
		/// <summary>
		/// Current texture slot index (can only starts at 1 -> 0 is reserved to defaultTexture)
		/// </summary>
		uint32_t TextureSlotIndex = 1;

		struct CameraData
		{
			glm::mat4 ViewProjection;
			//glm::mat4 ModelMatrix;
			//glm::mat3 NormalMatrix;
			glm::vec3 CameraPosition;
		};

		struct ShadowBufferData
		{
			glm::mat4 LightViewProjection = glm::mat4(1.0f);
			glm::ivec4 Settings = glm::ivec4(0);
		};
		ShadowBufferData shadowData;

		struct LightBufferData
		{
			std::array<glm::vec4, MaxLights> PointPositions{};
			std::array<glm::vec4, MaxLights> PointColors{};
			std::array<glm::vec4, MaxLights> DirectionalDirections{};
			std::array<glm::vec4, MaxLights> DirectionalColors{};
			glm::ivec4 Counts = glm::ivec4(0);
		};

		LightBufferData Lights;
		CameraData cameraData;

		Renderer2D::Statistics Stats;

		glm::vec4 QuadVertexPositions[4];
		glm::vec4 QuadVertexNormal[4];

		glm::vec4 SphereVertexPositions[resolution * resolution * 6];
		glm::vec4 SphereVertexNormals[resolution * resolution * 6];
		glm::vec4 SphereVertexTangents[resolution * resolution * 6];
		glm::vec4 SphereVertexBitangents[resolution * resolution * 6];
		glm::vec2 SphereTexCoords[resolution * resolution * 6];
	};

	static Renderer2DData s_Data;
	static glm::vec2 defaultTexCoord[] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };

	static void BindPBRShaderForRendering()
	{
		s_Data.PBRShader->Bind();
		s_Data.PBRShader->SetInt("u_ShadowMap", 3);
		s_Data.ShadowFramebuffer->BindDepthAttachment(3);
	}

	static bool EnsureMeshRenderData(MeshRendererComponent& src, int entityID)
	{
		if (src.RenderData)
			return true;
		if (!src.Mesh)
			return false;

		const Asset::MeshData& meshData = src.Mesh->GetMeshData();
		if (meshData.vertices.empty() || meshData.indices.empty())
			return false;
		if (meshData.vertices.size() > std::numeric_limits<uint32_t>::max() / sizeof(MeshVertex)
			|| meshData.indices.size() > std::numeric_limits<uint32_t>::max())
		{
			ODC_CORE_ERROR("Mesh is too large to upload: {0}", src.MeshPath);
			return false;
		}

		std::vector<MeshVertex> vertices;
		vertices.reserve(meshData.vertices.size());
		for (const Asset::VertexPosition& source : meshData.vertices)
		{
			MeshVertex vertex{};
			vertex.Position = source.pos;
			vertex.Color = src.Color * source.color;
			vertex.TexCoord = source.texCoord;
			vertex.TexIndex = 0.0f;
			vertex.TilingFactor = src.TilingFactor;
			vertex.Normal = source.normal;
			vertex.Roughness = src.Roughness;
			vertex.Metallic = src.Metallic;
			vertex.AO = src.AO;
			vertex.EntityID = entityID;
			vertex.Tangent = source.tangent;
			vertex.Bitangent = source.bitangent;
			vertices.emplace_back(vertex);
		}

		src.RenderData = VertexArray::Create();
		auto vertexBuffer = VertexBuffer::Create(reinterpret_cast<float*>(vertices.data()), static_cast<uint32_t>(vertices.size() * sizeof(MeshVertex)));
		vertexBuffer->SetLayout({
			{ ShaderDataType::Float3, "a_Position" },
			{ ShaderDataType::Float4, "a_Color" },
			{ ShaderDataType::Float2, "a_TexCoord" },
			{ ShaderDataType::Float, "a_TexIndex" },
			{ ShaderDataType::Float, "a_TilingFactor" },
			{ ShaderDataType::Float3, "a_Normal" },
			{ ShaderDataType::Float, "a_Roughness" },
			{ ShaderDataType::Float, "a_Metallic" },
			{ ShaderDataType::Float, "a_AO" },
			{ ShaderDataType::Int, "a_EntityID" },
			{ ShaderDataType::Float3, "a_Tangent" },
			{ ShaderDataType::Float3, "a_Bitangent" }
		});
		src.RenderData->AddVertexBuffer(vertexBuffer);

		std::vector<uint32_t> indices = meshData.indices;
		auto indexBuffer = IndexBuffer::Create(indices.data(), static_cast<uint32_t>(indices.size()));
		src.RenderData->SetIndexBuffer(indexBuffer);
		return true;
	}

	void Renderer2D::Init()
	{

		s_Data.quadVertexArray = VertexArray::Create();
		s_Data.SphereVertexArray = VertexArray::Create();

		s_Data.vertexBuffer = VertexBuffer::Create(s_Data.MaxVerticesPerDrawCall * sizeof(QuadVertex));
		s_Data.vertexBuffer->SetLayout({
			{ ShaderDataType::Float3, "a_Position" },
			{ ShaderDataType::Float4, "a_Color" },
			{ ShaderDataType::Float2, "a_TexCoord" },
			{ ShaderDataType::Float, "a_TexIndex" },
			{ ShaderDataType::Float, "a_TilingFactor" },
			{ ShaderDataType::Float3, "a_Normal"},
			{ ShaderDataType::Float, "a_Roughness"},
			{ ShaderDataType::Float, "a_Metallic"},
			{ ShaderDataType::Float, "a_AO"},
			{ ShaderDataType::Int, "a_EntityID"},
			{ ShaderDataType::Float3, "a_Tangent"},
			{ ShaderDataType::Float3, "a_Bitangent"},
			});
		s_Data.quadVertexArray->AddVertexBuffer(s_Data.vertexBuffer);


		s_Data.sphereVertexBuffer = VertexBuffer::Create(s_Data.MaxVerticesPerDrawCall * sizeof(SphereVertex));
		s_Data.sphereVertexBuffer->SetLayout({
			{ ShaderDataType::Float3, "a_Position" },
			{ ShaderDataType::Float4, "a_Color" },
			{ ShaderDataType::Float2, "a_TexCoord" },
			{ ShaderDataType::Float, "a_TexIndex" },
			{ ShaderDataType::Float, "a_TilingFactor" },
			{ ShaderDataType::Float3, "a_Normal"},
			{ ShaderDataType::Float, "a_Roughness"},
			{ ShaderDataType::Float, "a_Metallic"},
			{ ShaderDataType::Float, "a_AO"},
			{ ShaderDataType::Int, "a_EntityID"},
			{ ShaderDataType::Float3, "a_Tangent"},
			{ ShaderDataType::Float3, "a_Bitangent"},
			});
		s_Data.SphereVertexArray->AddVertexBuffer(s_Data.sphereVertexBuffer);

		s_Data.QuadVertexBufferBase = new QuadVertex[s_Data.MaxVerticesPerDrawCall];
		s_Data.SphereVertexBufferBase = new SphereVertex[s_Data.MaxVerticesPerDrawCall];

		uint32_t* quadIndices = new uint32_t[s_Data.MaxIndices];

		uint32_t offset = 0;
		for (uint32_t i = 0; i < s_Data.MaxIndices; i += 6)
		{
			quadIndices[i + 0] = offset + 0;
			quadIndices[i + 1] = offset + 1;
			quadIndices[i + 2] = offset + 2;

			quadIndices[i + 3] = offset + 2;
			quadIndices[i + 4] = offset + 3;
			quadIndices[i + 5] = offset + 0;

			offset += 4;
		}

		Ref<IndexBuffer> quadIB = IndexBuffer::Create(quadIndices, s_Data.MaxIndices);
		s_Data.quadVertexArray->SetIndexBuffer(quadIB);
		delete[] quadIndices;

		//Default texture creation.
		s_Data.defaultAlbedoTexture = Texture2D::Create("assets/textures/DefaultWhite.png");

		//Default normal texture (normal pointing up)
		s_Data.defaultNormalTexture = Texture2D::Create("assets/textures/DefaultNormal.png");

		//Default ORM texture (R: 1.0, G: 1.0, B: 0.0)
		s_Data.defaultORMTexture = Texture2D::Create("assets/textures/DefaultWhite.png");

		int32_t samplers[s_Data.MaxTextureSlot];
		for (uint32_t i = 0; i < s_Data.MaxTextureSlot; i++)
			samplers[i] = i;

		//s_Data.unlitShader = Shader::Create("assets/shaders/Unlit.glsl");
		s_Data.PBRShader = Shader::Create("assets/shaders/pbr.glsl");
		s_Data.ShadowShader = Shader::Create("assets/shaders/shadow.glsl");

		FramebufferSpecification shadowFramebufferSpec{};
		shadowFramebufferSpec.Width = 2048;
		shadowFramebufferSpec.Height = 2048;
		shadowFramebufferSpec.Attachments = { FramebufferTextureFormat::DEPTH32F };
		s_Data.ShadowFramebuffer = Framebuffer::Create(shadowFramebufferSpec);
		BindPBRShaderForRendering();

		s_Data.TextureSlots[0] = s_Data.defaultAlbedoTexture;

		s_Data.QuadVertexPositions[0] = { -0.5f, -0.5f, 0.0f, 1.0f };
		s_Data.QuadVertexPositions[1] = { 0.5f, -0.5f, 0.0f, 1.0f };
		s_Data.QuadVertexPositions[2] = { 0.5f,  0.5f, 0.0f, 1.0f };
		s_Data.QuadVertexPositions[3] = { -0.5f,  0.5f, 0.0f, 1.0f };

		s_Data.QuadVertexNormal[0] = { 0.0f, 0.0f, 1.0f, 0.0f };
		s_Data.QuadVertexNormal[1] = { 0.0f, 0.0f, 1.0f, 0.0f };
		s_Data.QuadVertexNormal[2] = { 0.0f, 0.0f, 1.0f, 0.0f };
		s_Data.QuadVertexNormal[3] = { 0.0f, 0.0f, 1.0f, 0.0f };

		CalculateSphereVertices();

		s_Data.m_CameraBuffer = UniformBuffer::Create(sizeof(Renderer2DData::CameraData), 0, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_LightBuffer = UniformBuffer::Create(sizeof(Renderer2DData::LightBufferData), 1, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ModelBuffer = UniformBuffer::Create(sizeof(glm::mat4), 2, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowDataBuffer = UniformBuffer::Create(sizeof(Renderer2DData::ShadowBufferData), 3, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowCameraBuffer = UniformBuffer::Create(sizeof(glm::mat4), 4, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowModelBuffer = UniformBuffer::Create(sizeof(glm::mat4), 5, BufferUsageType::DYNAMIC_DRAW);
	}

	void Renderer2D::Shutdown()
	{
		//ODC_PROFILE_FUNCTION();

		delete[] s_Data.QuadVertexBufferBase;
	}

	void Renderer2D::BeginScene(const OrthographicCamera& camera)
	{

		s_Data.unlitShader->Bind();
		s_Data.unlitShader->SetMat4("u_ViewProjection", camera.GetViewProjectionMatrix());

		StartBatch();
	}


	void Renderer2D::BeginScene(const Camera& camera, glm::mat4 transform)
	{
		s_Data.shadowData.Settings = glm::ivec4(0);
		s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
		s_Data.Lights = Renderer2DData::LightBufferData{};
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
		s_Data.cameraData.ViewProjection = camera.GetProjection() * glm::inverse(transform);
		s_Data.cameraData.CameraPosition = glm::vec3(transform[3]);

		s_Data.PBRShader->Bind();
		s_Data.m_CameraBuffer->Bind();
		s_Data.m_CameraBuffer->SetData(0, sizeof(Renderer2DData::CameraData), &s_Data.cameraData);
		s_Data.m_CameraBuffer->Unbind();

		StartBatch();
	}

	void Renderer2D::BeginScene(const EditorCamera& camera)
	{
		s_Data.shadowData.Settings = glm::ivec4(0);
		s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
		s_Data.Lights = Renderer2DData::LightBufferData{};
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
		s_Data.cameraData.ViewProjection = camera.GetViewProjection();
		s_Data.cameraData.CameraPosition = camera.GetPosition();
		//s_Data.cameraData.ModelMatrix = modelMatrix;

		s_Data.PBRShader->Bind();
		s_Data.m_CameraBuffer->Bind();
		s_Data.m_CameraBuffer->SetData(0, sizeof(Renderer2DData::CameraData), &(s_Data.cameraData));
		s_Data.m_CameraBuffer->Unbind();


		StartBatch();
	}

	void Renderer2D::EndScene()
	{
		Flush();
	}

	void Renderer2D::BeginShadowPass(const glm::mat4& lightViewProjection, int directionalLightIndex)
	{
		s_Data.shadowData.LightViewProjection = lightViewProjection;
		s_Data.shadowData.Settings = glm::ivec4(1, directionalLightIndex, 0, 0);
		s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
		s_Data.m_ShadowCameraBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(lightViewProjection));
		s_Data.ShadowFramebuffer->Bind();
		s_Data.ShadowFramebuffer->ClearDepth();
		RenderCommand::SetPolygonOffset(true, 1.1f, 4.0f);
		s_Data.ShadowShader->Bind();
	}

	void Renderer2D::DrawMeshShadow(const glm::mat4& transform, MeshRendererComponent& src, int entityID)
	{
		if (!EnsureMeshRenderData(src, entityID))
			return;

		s_Data.m_ShadowModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(transform));
		RenderCommand::DrawIndexed(src.RenderData);
	}

	void Renderer2D::EndShadowPass()
	{
		RenderCommand::SetPolygonOffset(false);
		s_Data.ShadowFramebuffer->Unbind();
		s_Data.ShadowFramebuffer->BindDepthAttachment(3);
	}

	void Renderer2D::Flush()
	{
		if (s_Data.QuadIndexCount)
		{
			uint32_t dataSize = (uint32_t)((uint8_t*)s_Data.QuadVertexBufferPtr - (uint8_t*)s_Data.QuadVertexBufferBase);
			s_Data.vertexBuffer->SetData(s_Data.QuadVertexBufferBase, dataSize);

			// Bind textures
			for (uint32_t i = 0; i < s_Data.TextureSlotIndex; i++)
				s_Data.TextureSlots[i]->Bind(0);

			if (s_Data.NormalMapSlot)
				s_Data.NormalMapSlot->Bind(1);
			else
				s_Data.defaultNormalTexture->Bind(1);

			if (s_Data.ORMMapSlot)
				s_Data.ORMMapSlot->Bind(2);
			else
				s_Data.defaultORMTexture->Bind(2);

			BindPBRShaderForRendering();
			const glm::mat4 identity(1.0f);
			s_Data.m_ModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(identity));
			RenderCommand::DrawIndexed(s_Data.quadVertexArray, s_Data.QuadIndexCount);
			//s_Data.Stats.DrawCalls++;
		}
		if (s_Data.SphereIndexCount)
		{
			uint32_t dataSize = (uint32_t)((uint8_t*)s_Data.SphereVertexBufferPtr - (uint8_t*)s_Data.SphereVertexBufferBase);
			s_Data.sphereVertexBuffer->SetData(s_Data.SphereVertexBufferBase, dataSize);

			// Bind textures
			for (uint32_t i = 0; i < s_Data.TextureSlotIndex; i++)
				s_Data.TextureSlots[i]->Bind(0);

			if (s_Data.NormalMapSlot)
				s_Data.NormalMapSlot->Bind(1);
			else
				s_Data.defaultNormalTexture->Bind(1);

			if (s_Data.ORMMapSlot)
				s_Data.ORMMapSlot->Bind(2);
			else
				s_Data.defaultORMTexture->Bind(2);

			BindPBRShaderForRendering();
			const glm::mat4 identity(1.0f);
			s_Data.m_ModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(identity));
			RenderCommand::DrawIndexed(s_Data.SphereVertexArray, s_Data.SphereIndexCount);
		}
		s_Data.Stats.DrawCalls++;
	}

	void Renderer2D::NextBatch()
	{
		Flush();
		StartBatch();
	}

	void Renderer2D::StartBatch()
	{
		s_Data.QuadIndexCount = 0;
		s_Data.QuadVertexBufferPtr = s_Data.QuadVertexBufferBase;

		s_Data.SphereIndexCount = 0;
		s_Data.SphereVertexBufferPtr = s_Data.SphereVertexBufferBase;

		s_Data.TextureSlotIndex = 1;
	}

	void Renderer2D::CalculateSphereVertices()
	{
		// Validate resolution
		if (s_Data.resolution < 2)
		{
			ODC_CORE_WARN("Sphere resolution must be at least 2, got {}", s_Data.resolution);
			return;
		}

		constexpr glm::vec3 directions[6] = {
			{ 0.0f, 0.0f, 1.0f },  // forward
			{ 1.0f, 0.0f, 0.0f },  // right
			{ 0.0f, 0.0f, -1.0f }, // back
			{ -1.0f, 0.0f, 0.0f }, // left
			{ 0.0f, 1.0f, 0.0f },  // up
			{ 0.0f, -1.0f, 0.0f }  // down
		};

		const uint32_t verticesPerFace = s_Data.resolution * s_Data.resolution;
		const uint32_t indicesPerFace = (s_Data.resolution - 1) * (s_Data.resolution - 1) * 6;
		const uint32_t totalIndices = indicesPerFace * 6;

		// Use stack allocation if possible, otherwise heap
		std::unique_ptr<uint32_t[]> quadIndices(new uint32_t[totalIndices]);
		uint32_t globalTriIndex = 0;

		for (uint32_t faceIdx = 0; faceIdx < 6; ++faceIdx)
		{
			const glm::vec3 localUp = directions[faceIdx];
			const uint32_t vertexOffset = verticesPerFace * faceIdx;

			// Calculate orthogonal basis vectors for this face
			glm::vec3 axisA = glm::normalize(glm::vec3(localUp.y, localUp.z, localUp.x));
			glm::vec3 axisB = glm::cross(localUp, axisA);

			// Generate vertices for this face
			for (uint32_t y = 0; y < s_Data.resolution; ++y)
			{
				for (uint32_t x = 0; x < s_Data.resolution; ++x)
				{
					const uint32_t vertexIndex = x + y * s_Data.resolution;
					const uint32_t globalIndex = vertexIndex + vertexOffset;

					// Calculate texture coordinates
					const glm::vec2 texCoord = glm::vec2(x, y) / static_cast<float>(s_Data.resolution - 1);
					s_Data.SphereTexCoords[globalIndex] = texCoord;

					// Map to unit cube, then normalize to unit sphere
					const glm::vec2 percent = texCoord * 2.0f - 1.0f;
					const glm::vec3 pointOnCube = localUp + percent.x * axisA + percent.y * axisB;
					const glm::vec3 pointOnSphere = glm::normalize(pointOnCube);

					s_Data.SphereVertexPositions[globalIndex] = glm::vec4(pointOnSphere, 1.0f);

					// Generate indices (quads as two triangles)
					if (x < s_Data.resolution - 1 && y < s_Data.resolution - 1)
					{
						const uint32_t v0 = vertexIndex + vertexOffset;
						const uint32_t v1 = vertexIndex + 1 + vertexOffset;
						const uint32_t v2 = vertexIndex + s_Data.resolution + vertexOffset;
						const uint32_t v3 = vertexIndex + s_Data.resolution + 1 + vertexOffset;

						// First triangle
						quadIndices[globalTriIndex++] = v0;
						quadIndices[globalTriIndex++] = v2;
						quadIndices[globalTriIndex++] = v3;

						// Second triangle
						quadIndices[globalTriIndex++] = v0;
						quadIndices[globalTriIndex++] = v3;
						quadIndices[globalTriIndex++] = v1;
					}
				}
			}
		}

		// Upload indices to GPU
		Ref<IndexBuffer> sphereIndexBuffer = IndexBuffer::Create(quadIndices.get(), totalIndices);
		s_Data.SphereVertexArray->SetIndexBuffer(sphereIndexBuffer);

		// Calculate normals, tangents, and bitangents
		const uint32_t totalVertices = verticesPerFace * 6;
		for (uint32_t i = 0; i < totalVertices; ++i)
		{
			// For a sphere, normal is just the normalized position
			const glm::vec3 normal = glm::vec3(s_Data.SphereVertexPositions[i]);
			
			// Calculate tangent perpendicular to normal
			// Choose a reference vector that's not parallel to normal
			const glm::vec3 referenceUp = (std::abs(normal.y) < 0.9f) ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
			const glm::vec3 tangent = glm::normalize(glm::cross(referenceUp, normal));
			const glm::vec3 bitangent = glm::cross(normal, tangent);

			s_Data.SphereVertexNormals[i] = glm::vec4(normal, 0.0f);
			s_Data.SphereVertexTangents[i] = glm::vec4(tangent, 0.0f);
			s_Data.SphereVertexBitangents[i] = glm::vec4(bitangent, 0.0f);
		}
	}

	void Renderer2D::DrawQuad(const glm::mat4& transform, const glm::vec4& color, int entityID)
	{
		if (s_Data.SphereIndexCount >= Renderer2DData::MaxIndices)
			NextBatch();

		constexpr size_t quadVertexCount = 4;
		float textureIndex = 0.0f;
		float tilingFactor = 1.0f;
		float Roughness = 1.0f;
		float Metallic = 1.0f;
		float AO = 1.0f;

		for (size_t i = 0; i < quadVertexCount; i++)
		{
			s_Data.QuadVertexBufferPtr->Position = transform * s_Data.QuadVertexPositions[i];
			s_Data.QuadVertexBufferPtr->Color = color;
			s_Data.QuadVertexBufferPtr->TexCoord = defaultTexCoord[i];
			s_Data.QuadVertexBufferPtr->TexIndex = textureIndex;
			s_Data.QuadVertexBufferPtr->TilingFactor = tilingFactor;
			s_Data.QuadVertexBufferPtr->Normal = transform * s_Data.QuadVertexNormal[i];
			s_Data.QuadVertexBufferPtr->Roughness = Roughness;
			s_Data.QuadVertexBufferPtr->Metallic = Metallic;
			s_Data.QuadVertexBufferPtr->AO = AO;
			s_Data.QuadVertexBufferPtr->EntityID = entityID;
			s_Data.QuadVertexBufferPtr++;
		}

		s_Data.QuadIndexCount += 6;

		s_Data.Stats.QuadCount++;
	}

	void Odysseus::Renderer2D::DrawQuad(const glm::mat4& transform, const Ref<Texture2D>& texture, const Ref<Texture2D>& normalMap, const Ref<Texture2D>& ormMap, float Roughness, float Metallic, float AO, float tilingFactor, const glm::vec4& tintColor, int entityID)
	{
		constexpr size_t quadVertexCount = 4;

		if (s_Data.QuadIndexCount >= Renderer2DData::MaxIndices)
			NextBatch();

		float textureIndex = 0.0f;
		for (uint32_t i = 1; i < s_Data.TextureSlotIndex; i++)
		{
			if (*s_Data.TextureSlots[i] == *texture)
			{
				textureIndex = (float)i;
				break;
			}
		}

		if (textureIndex == 0.0f)
		{
			if (s_Data.TextureSlotIndex >= Renderer2DData::MaxTextureSlot)
				NextBatch();

			// if texture not found, add to slot
			textureIndex = (float)s_Data.TextureSlotIndex;
			s_Data.TextureSlots[textureIndex] = texture;
			s_Data.TextureSlotIndex++;
		}

		s_Data.NormalMapSlot = normalMap;
		s_Data.ORMMapSlot = ormMap;
		for (size_t i = 0; i < quadVertexCount; i++)
		{
			s_Data.QuadVertexBufferPtr->Position = transform * s_Data.QuadVertexPositions[i];
			s_Data.QuadVertexBufferPtr->Color = tintColor;
			s_Data.QuadVertexBufferPtr->TexCoord = defaultTexCoord[i];
			s_Data.QuadVertexBufferPtr->TexIndex = textureIndex;
			s_Data.QuadVertexBufferPtr->TilingFactor = tilingFactor;
			s_Data.QuadVertexBufferPtr->Normal = transform * s_Data.QuadVertexNormal[i];
			s_Data.QuadVertexBufferPtr->Roughness = Roughness;
			s_Data.QuadVertexBufferPtr->Metallic = Metallic;
			s_Data.QuadVertexBufferPtr->AO = AO;
			s_Data.QuadVertexBufferPtr->EntityID = entityID;
			s_Data.QuadVertexBufferPtr++;
		}

		s_Data.QuadIndexCount += 6;

		s_Data.Stats.QuadCount++;
	}

	void Renderer2D::DrawCube(const glm::mat4& transform, const glm::vec4& color, int entityID)
	{
		// Similar to DrawQuad, but using cube vertices and normals

		/*constexpr size_t quadVertexCount = 36;
		float textureIndex = 0.0f;
		float tilingFactor = 1.0f;

		for (size_t i = 0; i < quadVertexCount; i++)
		{
			s_Data.CubeVertexBufferPtr->Position = transform * s_Data.CubeVertexPosition[i];
			s_Data.CubeVertexBufferPtr->Normal = transform * s_Data.CubeVertexNormal[i];
			s_Data.CubeVertexBufferPtr->Color = color;
			s_Data.CubeVertexBufferPtr->TexCoord = defaultTexCoord[i%4];
			s_Data.CubeVertexBufferPtr->TexIndex = textureIndex;
			s_Data.CubeVertexBufferPtr->TilingFactor = tilingFactor;
			s_Data.CubeVertexBufferPtr->EntityID = entityID;
			s_Data.CubeVertexBufferPtr++;
		}

		s_Data.QuadIndexCount += 6;

		s_Data.Stats.QuadCount+=6;*/
	}

	void Renderer2D::DrawSprite(const glm::mat4& transform, SpriteRendererComponent& src, int entityID)
	{
		if (src.Albedo)
		{
			DrawQuad(transform, src.Albedo, src.NormalMap, src.ORMMap, src.Roughness, src.Metallic, src.AO, src.TilingFactor, src.Color, entityID);
		}
		else
		{
			DrawQuad(transform, src.Color, entityID);
		}
	}

	void Renderer2D::DrawMesh(const glm::mat4& transform, MeshRendererComponent& src, int entityID)
	{
		if (!EnsureMeshRenderData(src, entityID))
			return;

		Flush();
		BindPBRShaderForRendering();
		s_Data.m_ModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(transform));
		(src.Albedo ? src.Albedo : s_Data.defaultAlbedoTexture)->Bind(0);
		(src.NormalMap ? src.NormalMap : s_Data.defaultNormalTexture)->Bind(1);
		(src.ORMMap ? src.ORMMap : s_Data.defaultORMTexture)->Bind(2);
		RenderCommand::DrawIndexed(src.RenderData);
	}

	void Renderer2D::DrawPointLight(const glm::vec3& position, const glm::vec3& color, float intensity, float radius, int entityID)
	{
		(void)radius;
		(void)entityID;
		if (s_Data.Lights.Counts.x >= static_cast<int>(Renderer2DData::MaxLights))
		{
			ODC_CORE_WARN("Point light limit ({0}) reached; additional lights are ignored", Renderer2DData::MaxLights);
			return;
		}

		const size_t index = static_cast<size_t>(s_Data.Lights.Counts.x++);
		s_Data.Lights.PointPositions[index] = glm::vec4(position, intensity);
		s_Data.Lights.PointColors[index] = glm::vec4(color, 1.0f);
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
	}

	void Renderer2D::DrawDirectionalLight(const glm::vec3& direction, const glm::vec3& color, float intensity, float radius, int entityID)
	{
		(void)radius;
		(void)entityID;
		if (s_Data.Lights.Counts.y >= static_cast<int>(Renderer2DData::MaxLights))
		{
			ODC_CORE_WARN("Directional light limit ({0}) reached; additional lights are ignored", Renderer2DData::MaxLights);
			return;
		}

		const size_t index = static_cast<size_t>(s_Data.Lights.Counts.y++);
		s_Data.Lights.DirectionalDirections[index] = glm::vec4(direction, intensity);
		s_Data.Lights.DirectionalColors[index] = glm::vec4(color, 1.0f);
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
	}

	void Renderer2D::DrawSphere(const glm::mat4& transform, const glm::vec4& color, int entityID)
	{
		if (s_Data.SphereIndexCount >= Renderer2DData::MaxIndices)
			NextBatch();

		constexpr size_t sphereVertexCount = s_Data.resolution * s_Data.resolution * 6;
		float textureIndex = 0.0f;
		float tilingFactor = 1.0f;
		float Roughness = 1.0f;
		float Metallic = 1.0f;
		float AO = 1.0f;

		glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(transform)));

		for (size_t i = 0; i < sphereVertexCount; i++)
		{
			s_Data.SphereVertexBufferPtr->Position = transform * s_Data.SphereVertexPositions[i];
			s_Data.SphereVertexBufferPtr->Color = color;
			s_Data.SphereVertexBufferPtr->TexCoord = s_Data.SphereTexCoords[i];
			s_Data.SphereVertexBufferPtr->TexIndex = textureIndex;
			s_Data.SphereVertexBufferPtr->TilingFactor = tilingFactor;
			s_Data.SphereVertexBufferPtr->Normal = glm::normalize(normalMatrix * glm::vec3(s_Data.SphereVertexNormals[i]));
			s_Data.SphereVertexBufferPtr->Roughness = Roughness;
			s_Data.SphereVertexBufferPtr->Metallic = Metallic;
			s_Data.SphereVertexBufferPtr->AO = AO;
			s_Data.SphereVertexBufferPtr->EntityID = entityID;
			s_Data.SphereVertexBufferPtr->Tangent =  glm::vec3(s_Data.SphereVertexTangents[i]);
			s_Data.SphereVertexBufferPtr->Bitangent = glm::vec3(s_Data.SphereVertexBitangents[i]);
			s_Data.SphereVertexBufferPtr++;
		}

		s_Data.SphereIndexCount += (s_Data.resolution - 1) * (s_Data.resolution - 1) * 6 * 6;

		s_Data.Stats.QuadCount += sphereVertexCount / 4.0f;
	}

	void Renderer2D::DrawSphere(const glm::mat4& transform, const Ref<Texture2D>& albedo, const MaterialProperties& materials, const Ref<Texture2D>& normalMap, const Ref<Texture2D>& ormMap, const glm::vec4& tintColor, int entityID)
	{
		constexpr size_t sphereVertexCount = s_Data.resolution * s_Data.resolution * 6;

		if (s_Data.SphereIndexCount >= Renderer2DData::MaxIndices)
			NextBatch();

		float textureIndex = 0.0f;
		for (uint32_t i = 1; i < s_Data.TextureSlotIndex; i++)
		{
			if (*s_Data.TextureSlots[i] == *albedo)
			{
				textureIndex = (float)i;
				break;
			}
		}

		if (textureIndex == 0.0f)
		{
			if (s_Data.TextureSlotIndex >= Renderer2DData::MaxTextureSlot)
				NextBatch();

			// if texture not found, add to slot
			textureIndex = (float)s_Data.TextureSlotIndex;
			s_Data.TextureSlots[textureIndex] = albedo;
			s_Data.TextureSlotIndex++;
		}

		glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(transform)));

		s_Data.NormalMapSlot = normalMap;
		s_Data.ORMMapSlot = ormMap;
		for (size_t i = 0; i < sphereVertexCount; i++)
		{
			s_Data.SphereVertexBufferPtr->Position = transform * s_Data.SphereVertexPositions[i];
			s_Data.SphereVertexBufferPtr->Color = tintColor;
			s_Data.SphereVertexBufferPtr->TexCoord = s_Data.SphereTexCoords[i];
			s_Data.SphereVertexBufferPtr->TexIndex = textureIndex;
			s_Data.SphereVertexBufferPtr->TilingFactor = materials.tilingFactor;
			s_Data.SphereVertexBufferPtr->Normal = glm::normalize(normalMatrix * glm::vec3(s_Data.SphereVertexNormals[i]));
			s_Data.SphereVertexBufferPtr->Roughness = materials.roughness;
			s_Data.SphereVertexBufferPtr->Metallic = materials.metallic;
			s_Data.SphereVertexBufferPtr->AO = materials.ao;
			s_Data.SphereVertexBufferPtr->EntityID = entityID;
			s_Data.SphereVertexBufferPtr->Tangent = glm::vec3(s_Data.SphereVertexTangents[i]);
			s_Data.SphereVertexBufferPtr->Bitangent = glm::vec3(s_Data.SphereVertexBitangents[i]);
			s_Data.SphereVertexBufferPtr++;
		}

		s_Data.SphereIndexCount += (s_Data.resolution - 1) * (s_Data.resolution - 1) * 6 * 6;

		s_Data.Stats.QuadCount += sphereVertexCount / 4.0f;
	}

	void Renderer2D::DrawSphere(const glm::mat4& transform, const SphereRendererComponent& src, int entityID)
	{
		if (src.Albedo)
		{
			MaterialProperties materials(src.Roughness, src.Metallic, src.AO, src.TilingFactor);
			DrawSphere(transform, src.Albedo, materials, src.NormalMap, src.ORMMap, src.Color, entityID);
		}
		else
		{
			DrawSphere(transform, src.Color, entityID);
		}
	}

	Renderer2D::Statistics Renderer2D::GetStats()
	{
		return s_Data.Stats;
	}

	void Renderer2D::ResetStats()
	{
		memset(&s_Data.Stats, 0, sizeof(Renderer2D::Statistics));
	}
}
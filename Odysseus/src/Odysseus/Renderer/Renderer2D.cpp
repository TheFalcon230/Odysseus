#include "odcpch.h"
#include "Odysseus/Renderer/Renderer2D.h"
#include "Odysseus/Renderer/Phaos.h"

#include "Odysseus/Renderer/VertexArray.h"
#include "Odysseus/Renderer/Shader.h"
#include "Odysseus/Renderer/UniformBuffer.h"
#include "Odysseus/Renderer/RenderCommand.h"
#include "Odysseus/Renderer/Framebuffer.h"

#include "Odysseus/Scene/Components.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glad/glad.h>
#include <cstring>
#include <algorithm>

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

		// Editor only
		int EntityID;
		glm::vec3 Tangent;
		glm::vec3 Bitangent;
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
		static const uint32_t MaxLights = Renderer2D::MaxPointLights;

		Ref<VertexArray> quadVertexArray;
		Ref<VertexBuffer> vertexBuffer;
		Ref<Shader> unlitShader;
		Ref<Shader> PBRShader, ShadowShader, SSGIShader, SkyAtmosphereShader, AntiAliasingShader;
		Ref<Framebuffer> ShadowFramebuffer, SSGISourceFramebuffer, SSGIOutputFramebuffer;
		Ref<Framebuffer> SSGIRawFramebuffer, SSGIFilterFramebufferA, SSGIFilterFramebufferB;
		Ref<Framebuffer> SSGIFirstBounceFramebuffer, SSGIHistoryFramebuffer;
		Ref<Framebuffer> AASourceFramebuffer, AAOutputFramebuffer, AAHistoryFramebuffer;
		Ref<VertexArray> ShadowSpriteVertexArray, SSGIVertexArray;
		Ref<VertexBuffer> ShadowSpriteVertexBuffer, SSGIVertexBuffer;
		Ref<Texture2D> defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture;

		Ref<UniformBuffer> m_CameraBuffer, m_LightBuffer, m_MaterialBuffer, m_ModelBuffer;
		Ref<UniformBuffer> m_ShadowCameraBuffer, m_ShadowModelBuffer, m_ShadowDataBuffer, m_SSGIDataBuffer, m_SkyAtmosphereBuffer, m_AADataBuffer;

		uint32_t SpriteIndexCount = 0;
		QuadVertex* SpriteVertexBufferBase = nullptr;
		QuadVertex* SpriteVertexBufferPtr = nullptr;

		std::array<Ref<Texture2D>, MaxTextureSlot> TextureSlots;
		Ref<Texture2D> NormalMapSlot;
		Ref<Texture2D> ORMMapSlot;
		/// <summary>
		/// Current texture slot index (can only starts at 1 -> 0 is reserved to defaultTexture)
		/// </summary>
		uint32_t TextureSlotIndex = 1;

		struct CameraData
		{
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			glm::mat4 View = glm::mat4(1.0f);
			glm::vec4 CameraPosition = glm::vec4(0.0f);
		};

		struct ShadowBufferData
		{
			std::array<glm::mat4, Renderer2D::DirectionalShadowCascadeCount> LightViewProjection{};
			glm::ivec4 Settings = glm::ivec4(0);
			glm::vec4 Parameters = glm::vec4(0.0f);
			glm::vec4 PointPositionAndRange = glm::vec4(0.0f);
			glm::vec4 CascadeSplits = glm::vec4(0.0f);
			std::array<glm::vec4, Renderer2D::DirectionalShadowCascadeCount> CascadeParameters{};
		};
		ShadowBufferData shadowData;

		struct SSGIBufferData
		{
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			glm::mat4 InverseViewProjection = glm::mat4(1.0f);
			glm::mat4 PreviousViewProjection = glm::mat4(1.0f);
			glm::vec4 CameraPositionAndIntensity = glm::vec4(0.0f);
			glm::vec4 Settings = glm::vec4(0.0f);
			glm::vec4 Parameters = glm::vec4(0.0f);
			glm::vec4 SurfaceParameters = glm::vec4(0.0f);
			glm::vec4 BounceParameters = glm::vec4(0.0f);
		};

		struct AntiAliasingBufferData
		{
			glm::vec4 Settings = glm::vec4(0.0f);
			glm::mat4 InverseViewProjection = glm::mat4(1.0f);
			glm::mat4 PreviousViewProjection = glm::mat4(1.0f);
		};

		struct SkyAtmosphereBufferData
		{
			glm::mat4 InverseViewProjection = glm::mat4(1.0f);
			glm::vec4 CameraPosition = glm::vec4(0.0f);
			glm::vec4 ZenithColor = glm::vec4(0.12f, 0.28f, 0.55f, 1.0f);
			glm::vec4 HorizonColor = glm::vec4(0.72f, 0.82f, 0.96f, 1.0f);
			glm::vec4 GroundColor = glm::vec4(0.16f, 0.15f, 0.14f, 1.0f);
			glm::vec4 SunDirectionAndIntensity = glm::vec4(0.0f, 0.8f, 0.2f, 8.0f);
			glm::vec4 Parameters = glm::vec4(0.35f, 0.9995f, 1.5f, 0.0f);
		};

		struct LightBufferData
		{
			std::array<glm::vec4, MaxLights> PointPositions{};
			std::array<glm::vec4, MaxLights> PointColors{};
			std::array<glm::ivec4, MaxLights> PointTemperatureAndMode{};
			std::array<glm::vec4, MaxLights> DirectionalDirections{};
			std::array<glm::vec4, MaxLights> DirectionalColors{};
			std::array<glm::ivec4, MaxLights> DirectionalTemperatureAndMode{};
			glm::ivec4 Counts = glm::ivec4(0);
		};

		LightBufferData Lights;
		CameraData cameraData;

		Renderer2D::Statistics Stats;

		glm::vec4 SpriteVertexPositions[4];
		glm::vec4 SpriteVertexNormal[4];
	};

	static Renderer2DData s_Data;
	// One owner for all shadow resources and pass state. Directional cascades and
	// point-light cube faces retain separate GPU storage because their projections,
	// resolutions and sampler types differ, but share allocation/binding/pass control.
	struct ShadowResources
	{
		GLuint PointFramebuffer = 0;
		GLuint PointCubeArray = 0;
		GLuint DirectionalFramebuffer = 0;
		GLuint DirectionalArray = 0;
		uint32_t DirectionalResolution = 2048;
		uint32_t DirectionalAllocatedResolution = 0;
		GLint PreviousFramebuffer = 0;
		GLint PreviousViewport[4] = {};
		bool PointFaceActive = false;
		bool DirectionalLayerActive = false;
	};
	static ShadowResources s_ShadowResources;
	static Renderer2D::RenderPass s_ActivePass = Renderer2D::RenderPass::PostProcessing;
	static bool s_IsPassActive = false;
	static glm::mat4 s_PreviousSSGIViewProjection(1.0f);
	static bool s_SSGIHistoryValid = false;
	static glm::mat4 s_PreviousAAViewProjection(1.0f);
	static bool s_AAHistoryValid = false;
	static uint32_t s_AAHistoryWidth = 0, s_AAHistoryHeight = 0;
	static int s_PreviousAAMode = 0;
	static uint32_t s_SSGIHistoryWidth = 0, s_SSGIHistoryHeight = 0;
	static glm::vec2 defaultTexCoord[] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };

	static void EnsurePointShadowResources();
	static void EnsureDirectionalShadowResources();

	static void BeginShadowTarget(GLuint framebuffer, GLuint texture, GLint layer, uint32_t resolution, bool polygonOffset)
	{
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s_ShadowResources.PreviousFramebuffer);
		glGetIntegerv(GL_VIEWPORT, s_ShadowResources.PreviousViewport);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texture, 0, layer);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			ODC_CORE_ERROR("Shadow target layer {0} framebuffer is incomplete", layer);
		glViewport(0, 0, resolution, resolution);
		RenderCommand::SetDepthTest(true);
		RenderCommand::SetDepthWrite(true);
		if (polygonOffset)
			RenderCommand::SetPolygonOffset(true, 1.1f, 4.0f);
		else
			RenderCommand::SetPolygonOffset(false);
		glClear(GL_DEPTH_BUFFER_BIT);
	}

	static void EndShadowTarget(GLuint texture, uint32_t textureUnit)
	{
		RenderCommand::SetPolygonOffset(false);
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(s_ShadowResources.PreviousFramebuffer));
		glViewport(s_ShadowResources.PreviousViewport[0], s_ShadowResources.PreviousViewport[1],
			s_ShadowResources.PreviousViewport[2], s_ShadowResources.PreviousViewport[3]);
		glBindTextureUnit(textureUnit, texture);
	}

	static void BindShadowResourcesForSampling()
	{
		EnsurePointShadowResources();
		EnsureDirectionalShadowResources();
		glBindTextureUnit(3, s_ShadowResources.DirectionalArray);
		glBindTextureUnit(4, s_ShadowResources.PointCubeArray);
	}

	static void BindPBRShaderForRendering()
	{
		s_Data.PBRShader->Bind();
		s_Data.PBRShader->SetInt("u_ShadowMap", 3);
		s_Data.PBRShader->SetInt("u_PointShadowMap", 4);
		BindShadowResourcesForSampling();
	}

	static void EnsureDirectionalShadowResources()
	{
		if (s_ShadowResources.DirectionalFramebuffer != 0 && s_ShadowResources.DirectionalAllocatedResolution == s_ShadowResources.DirectionalResolution)
			return;

		if (s_ShadowResources.DirectionalFramebuffer != 0)
			glDeleteFramebuffers(1, &s_ShadowResources.DirectionalFramebuffer);
		if (s_ShadowResources.DirectionalArray != 0)
			glDeleteTextures(1, &s_ShadowResources.DirectionalArray);

		glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &s_ShadowResources.DirectionalArray);
		glBindTexture(GL_TEXTURE_2D_ARRAY, s_ShadowResources.DirectionalArray);
		glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F, s_ShadowResources.DirectionalResolution, s_ShadowResources.DirectionalResolution, Renderer2D::DirectionalShadowCascadeCount, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
		const float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
		glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

		glCreateFramebuffers(1, &s_ShadowResources.DirectionalFramebuffer);
		GLint previousFramebuffer = 0;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, s_ShadowResources.DirectionalFramebuffer);
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, s_ShadowResources.DirectionalArray, 0, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			ODC_CORE_ERROR("Directional shadow framebuffer is incomplete");
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
		s_ShadowResources.DirectionalAllocatedResolution = s_ShadowResources.DirectionalResolution;
	}

	static void EnsurePointShadowResources()
	{
		if (s_ShadowResources.PointFramebuffer != 0)
			return;

		constexpr uint32_t shadowResolution = 1024;
		glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &s_ShadowResources.PointCubeArray);
		glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, s_ShadowResources.PointCubeArray);
		glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, GL_DEPTH_COMPONENT32F, shadowResolution, shadowResolution, 6 * Renderer2DData::MaxLights, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

		glCreateFramebuffers(1, &s_ShadowResources.PointFramebuffer);
		GLint previousFramebuffer = 0;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, s_ShadowResources.PointFramebuffer);
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, s_ShadowResources.PointCubeArray, 0, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			ODC_CORE_ERROR("Point-light shadow framebuffer is incomplete");
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
	}

	static bool EnsureMeshRenderData(MeshRendererComponent& src, int entityID)
	{
		const bool renderDataMatches = src.RenderData && src.Mesh
			&& src.RenderDataRevision == src.Mesh->GetRevision()
			&& std::memcmp(&src.RenderDataColorSnapshot, &src.Color, sizeof(glm::vec4)) == 0
			&& src.RenderDataTilingSnapshot == src.TilingFactor
			&& src.RenderDataRoughnessSnapshot == src.Roughness
			&& src.RenderDataMetallicSnapshot == src.Metallic
			&& src.RenderDataAOSnapshot == src.AO;
		if (renderDataMatches)
			return true;
		if (src.RenderData)
			src.RenderData = nullptr;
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
		src.RenderDataRevision = src.Mesh->GetRevision();
		src.RenderDataColorSnapshot = src.Color;
		src.RenderDataTilingSnapshot = src.TilingFactor;
		src.RenderDataRoughnessSnapshot = src.Roughness;
		src.RenderDataMetallicSnapshot = src.Metallic;
		src.RenderDataAOSnapshot = src.AO;
		return true;
	}

	bool Renderer2D::PrepareMesh(MeshRendererComponent& src, int entityID)
	{
		return EnsureMeshRenderData(src, entityID);
	}

	bool Renderer2D::SetDirectionalShadowResolution(uint32_t resolution)
	{
		if (resolution != 512 && resolution != 1024 && resolution != 2048)
		{
			ODC_CORE_ERROR("Unsupported directional shadow resolution {0}; use 512, 1024, or 2048", resolution);
			return false;
		}

		s_ShadowResources.DirectionalResolution = resolution;
		return true;
	}

	uint32_t Renderer2D::GetDirectionalShadowResolution()
	{
		return s_ShadowResources.DirectionalResolution;
	}

	void Renderer2D::Init()
	{

		s_Data.quadVertexArray = VertexArray::Create();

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


		s_Data.SpriteVertexBufferBase = new QuadVertex[s_Data.MaxVerticesPerDrawCall];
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
		s_Data.SSGIShader = Shader::Create("assets/shaders/ssgi.glsl");
		s_Data.AntiAliasingShader = Shader::Create("assets/shaders/anti_aliasing.glsl");
		s_Data.SkyAtmosphereShader = Shader::Create("assets/shaders/sky_atmosphere.glsl");
		s_Data.SSGIVertexArray = VertexArray::Create();
		float ssgiVertices[] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };
		s_Data.SSGIVertexBuffer = VertexBuffer::Create(ssgiVertices, sizeof(ssgiVertices));
		s_Data.SSGIVertexBuffer->SetLayout({ { ShaderDataType::Float2, "a_Position" } });
		s_Data.SSGIVertexArray->AddVertexBuffer(s_Data.SSGIVertexBuffer);
		uint32_t ssgiIndices[] = { 0, 1, 2 };
		s_Data.SSGIVertexArray->SetIndexBuffer(IndexBuffer::Create(ssgiIndices, 3));

		FramebufferSpecification ssgiFramebufferSpec{};
		ssgiFramebufferSpec.Width = 1;
		ssgiFramebufferSpec.Height = 1;
		ssgiFramebufferSpec.Attachments = { FramebufferTextureFormat::RBGA8 };
		s_Data.SSGISourceFramebuffer = Framebuffer::Create(ssgiFramebufferSpec);
		s_Data.SSGIOutputFramebuffer = Framebuffer::Create(ssgiFramebufferSpec);

		FramebufferSpecification ssgiGIFFramebufferSpec{};
		ssgiGIFFramebufferSpec.Width = 1;
		ssgiGIFFramebufferSpec.Height = 1;
		ssgiGIFFramebufferSpec.Attachments = { FramebufferTextureFormat::RGBA16F };
		s_Data.SSGIRawFramebuffer = Framebuffer::Create(ssgiGIFFramebufferSpec);
		s_Data.SSGIFilterFramebufferA = Framebuffer::Create(ssgiGIFFramebufferSpec);
		s_Data.SSGIFilterFramebufferB = Framebuffer::Create(ssgiGIFFramebufferSpec);
		s_Data.SSGIFirstBounceFramebuffer = Framebuffer::Create(ssgiGIFFramebufferSpec);
		s_Data.SSGIHistoryFramebuffer = Framebuffer::Create(ssgiGIFFramebufferSpec);

		FramebufferSpecification aaFramebufferSpec{};
		aaFramebufferSpec.Width = 1;
		aaFramebufferSpec.Height = 1;
		aaFramebufferSpec.Attachments = { FramebufferTextureFormat::RBGA8 };
		s_Data.AASourceFramebuffer = Framebuffer::Create(aaFramebufferSpec);
		s_Data.AAOutputFramebuffer = Framebuffer::Create(aaFramebufferSpec);
		s_Data.AAHistoryFramebuffer = Framebuffer::Create(aaFramebufferSpec);

		FramebufferSpecification shadowFramebufferSpec{};
		shadowFramebufferSpec.Width = 2048;
		shadowFramebufferSpec.Height = 2048;
		shadowFramebufferSpec.Attachments = { FramebufferTextureFormat::DEPTH32F };
		s_Data.ShadowFramebuffer = Framebuffer::Create(shadowFramebufferSpec);
		BindPBRShaderForRendering();

		Phaos::Init();

		s_Data.TextureSlots[0] = s_Data.defaultAlbedoTexture;

		s_Data.SpriteVertexPositions[0] = { -0.5f, -0.5f, 0.0f, 1.0f };
		s_Data.SpriteVertexPositions[1] = { 0.5f, -0.5f, 0.0f, 1.0f };
		s_Data.SpriteVertexPositions[2] = { 0.5f,  0.5f, 0.0f, 1.0f };
		s_Data.SpriteVertexPositions[3] = { -0.5f,  0.5f, 0.0f, 1.0f };

		for (glm::vec4& normal : s_Data.SpriteVertexNormal)
			normal = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f);

		std::array<QuadVertex, 4> shadowSpriteVertices{};
		shadowSpriteVertices[0].Position = { -0.5f, -0.5f, 0.0f };
		shadowSpriteVertices[1].Position = { 0.5f, -0.5f, 0.0f };
		shadowSpriteVertices[2].Position = { 0.5f, 0.5f, 0.0f };
		shadowSpriteVertices[3].Position = { -0.5f, 0.5f, 0.0f };
		s_Data.ShadowSpriteVertexArray = VertexArray::Create();
		s_Data.ShadowSpriteVertexBuffer = VertexBuffer::Create(reinterpret_cast<float*>(shadowSpriteVertices.data()), sizeof(shadowSpriteVertices));
		s_Data.ShadowSpriteVertexBuffer->SetLayout({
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
		s_Data.ShadowSpriteVertexArray->AddVertexBuffer(s_Data.ShadowSpriteVertexBuffer);
		uint32_t shadowSpriteIndices[] = { 0, 1, 2, 2, 3, 0 };
		s_Data.ShadowSpriteVertexArray->SetIndexBuffer(IndexBuffer::Create(shadowSpriteIndices, 6));

		s_Data.m_CameraBuffer = UniformBuffer::Create(sizeof(Renderer2DData::CameraData), 0, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_LightBuffer = UniformBuffer::Create(sizeof(Renderer2DData::LightBufferData), 1, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ModelBuffer = UniformBuffer::Create(sizeof(glm::mat4), 2, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowDataBuffer = UniformBuffer::Create(sizeof(Renderer2DData::ShadowBufferData), 3, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowCameraBuffer = UniformBuffer::Create(sizeof(glm::mat4), 4, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_ShadowModelBuffer = UniformBuffer::Create(sizeof(glm::mat4), 5, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_SSGIDataBuffer = UniformBuffer::Create(sizeof(Renderer2DData::SSGIBufferData), 6, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_SkyAtmosphereBuffer = UniformBuffer::Create(sizeof(Renderer2DData::SkyAtmosphereBufferData), 20, BufferUsageType::DYNAMIC_DRAW);
		s_Data.m_AADataBuffer = UniformBuffer::Create(sizeof(Renderer2DData::AntiAliasingBufferData), 7, BufferUsageType::DYNAMIC_DRAW);
	}

	void Renderer2D::Shutdown()
	{
		//ODC_PROFILE_FUNCTION();

		delete[] s_Data.SpriteVertexBufferBase;
		if (s_ShadowResources.PointFramebuffer != 0)
			glDeleteFramebuffers(1, &s_ShadowResources.PointFramebuffer);
		if (s_ShadowResources.PointCubeArray != 0)
			glDeleteTextures(1, &s_ShadowResources.PointCubeArray);
		if (s_ShadowResources.DirectionalFramebuffer != 0)
			glDeleteFramebuffers(1, &s_ShadowResources.DirectionalFramebuffer);
		if (s_ShadowResources.DirectionalArray != 0)
			glDeleteTextures(1, &s_ShadowResources.DirectionalArray);
		s_ShadowResources.PointFramebuffer = 0;
		s_ShadowResources.PointCubeArray = 0;
		s_ShadowResources.DirectionalFramebuffer = 0;
		s_ShadowResources.DirectionalArray = 0;

		Phaos::Shutdown();
	}

	void Renderer2D::BeginScene(const OrthographicCamera& camera)
	{

		s_Data.unlitShader->Bind();
		s_Data.unlitShader->SetMat4("u_ViewProjection", camera.GetViewProjectionMatrix());

		StartBatch();
	}


	void Renderer2D::BeginScene(const Camera& camera, glm::mat4 transform)
	{
		s_Data.Lights = Renderer2DData::LightBufferData{};
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
		s_Data.cameraData.View = glm::inverse(transform);
		s_Data.cameraData.ViewProjection = camera.GetProjection() * s_Data.cameraData.View;
		s_Data.cameraData.CameraPosition = glm::vec4(glm::vec3(transform[3]), 1.0f);

		s_Data.PBRShader->Bind();
		s_Data.m_CameraBuffer->Bind();
		s_Data.m_CameraBuffer->SetData(0, sizeof(Renderer2DData::CameraData), &s_Data.cameraData);
		s_Data.m_CameraBuffer->Unbind();


		StartBatch();
	}

	void Renderer2D::BeginScene(const EditorCamera& camera)
	{
		s_Data.Lights = Renderer2DData::LightBufferData{};
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
		s_Data.cameraData.View = camera.GetViewMatrix();
		s_Data.cameraData.ViewProjection = camera.GetViewProjection();
		s_Data.cameraData.CameraPosition = glm::vec4(camera.GetPosition(), 1.0f);
		//s_Data.cameraData.ModelMatrix = modelMatrix;

		s_Data.PBRShader->Bind();
		s_Data.m_CameraBuffer->Bind();
		s_Data.m_CameraBuffer->SetData(0, sizeof(Renderer2DData::CameraData), &(s_Data.cameraData));
		s_Data.m_CameraBuffer->Unbind();


		StartBatch();
	}

	void Renderer2D::DrawSkyAtmosphere(const glm::vec3& sunDirection)
	{
		Flush();

		Renderer2DData::SkyAtmosphereBufferData skyData{};
		skyData.InverseViewProjection = glm::inverse(s_Data.cameraData.ViewProjection);
		skyData.CameraPosition = s_Data.cameraData.CameraPosition;
		skyData.SunDirectionAndIntensity = glm::vec4(glm::normalize(sunDirection), 8.0f);
		s_Data.m_SkyAtmosphereBuffer->SetData(0, sizeof(skyData), &skyData);

		s_Data.SkyAtmosphereShader->Bind();
		RenderCommand::SetBlend(false);
		RenderCommand::SetDepthTest(false);
		RenderCommand::SetDepthWrite(false);
		RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
		RenderCommand::SetDepthWrite(true);
		RenderCommand::SetDepthTest(true);
		s_Data.PBRShader->Bind();
	}

	void Renderer2D::EndScene()
	{
		Flush();
	}

	void Renderer2D::BeginRenderPass(RenderPass pass)
	{
		if (s_IsPassActive)
		{
			ODC_CORE_WARN("Renderer pass is already active; ending the previous pass before starting a new one");
			EndRenderPass(s_ActivePass);
		}

		Flush();
		s_ActivePass = pass;
		s_IsPassActive = true;

		switch (pass)
		{
		case RenderPass::Shadow:
			s_Data.shadowData.Settings = glm::ivec4(0);
			s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
			break;
		case RenderPass::Geometry:
			BindPBRShaderForRendering();
			RenderCommand::SetBlend(false);
			RenderCommand::SetDepthTest(true);
			RenderCommand::SetDepthWrite(true);
			break;
		case RenderPass::Lighting:
			BindPBRShaderForRendering();
			RenderCommand::SetBlend(false);
			RenderCommand::SetDepthTest(true);
			RenderCommand::SetDepthWrite(false);
			break;
		case RenderPass::Transparent:
			BindPBRShaderForRendering();
			RenderCommand::SetBlend(true);
			RenderCommand::SetDepthTest(true);
			RenderCommand::SetDepthWrite(false);
			break;
		case RenderPass::PostProcessing:
			RenderCommand::SetDepthTest(false);
			RenderCommand::SetDepthWrite(false);
			break;
		}
	}

	void Renderer2D::EndRenderPass(RenderPass pass)
	{
		if (!s_IsPassActive || s_ActivePass != pass)
			return;

		Flush();
		if (pass == RenderPass::PostProcessing)
		{
			RenderCommand::SetDepthTest(true);
			RenderCommand::SetDepthWrite(true);
		}
		else if (pass == RenderPass::Transparent)
		{
			RenderCommand::SetBlend(false);
			RenderCommand::SetDepthWrite(true);
		}
		s_IsPassActive = false;
	}

	void Odysseus::Renderer2D::BeginShadowPass(const glm::mat4& lightViewProjection, int directionalLightIndex, float lightDepthRange, uint32_t shadowMapResolution, float worldUnitsPerTexel, int cascadeIndex, float cascadeFarDistance)
	{
		EnsureDirectionalShadowResources();
		BeginShadowTarget(s_ShadowResources.DirectionalFramebuffer, s_ShadowResources.DirectionalArray,
			cascadeIndex, shadowMapResolution, true);

		s_Data.shadowData.LightViewProjection[cascadeIndex] = lightViewProjection;
		s_Data.shadowData.CascadeSplits[cascadeIndex] = cascadeFarDistance;
		s_Data.shadowData.CascadeParameters[cascadeIndex] = glm::vec4(1.0f / std::max(lightDepthRange, 0.001f), worldUnitsPerTexel, 0.0f, 0.0f);
		s_Data.shadowData.Settings = glm::ivec4(1, directionalLightIndex, s_Data.shadowData.Settings.z, s_Data.shadowData.Settings.w);
		s_Data.shadowData.Parameters = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
		s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
		s_Data.m_ShadowCameraBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(lightViewProjection));
		s_Data.ShadowShader->Bind();
		s_ShadowResources.DirectionalLayerActive = true;
	}

	void Renderer2D::BeginPointShadowFace(const glm::mat4& lightViewProjection, const glm::vec3& lightPosition, float farPlane, int pointLightIndex, uint32_t faceIndex, uint32_t shadowMapResolution)
	{
		EnsurePointShadowResources();
		const uint32_t layer = static_cast<uint32_t>(pointLightIndex) * 6 + faceIndex;
		BeginShadowTarget(s_ShadowResources.PointFramebuffer, s_ShadowResources.PointCubeArray,
			static_cast<GLint>(layer), shadowMapResolution, false);

		s_Data.shadowData.Settings.z = pointLightIndex;
		s_Data.shadowData.Settings.w = 1;
		s_Data.shadowData.Parameters.z = 1.0f;
		s_Data.shadowData.PointPositionAndRange = glm::vec4(lightPosition, farPlane);
		s_Data.m_ShadowDataBuffer->SetData(0, sizeof(Renderer2DData::ShadowBufferData), &s_Data.shadowData);
		s_Data.m_ShadowCameraBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(lightViewProjection));
		s_Data.ShadowShader->Bind();
		s_ShadowResources.PointFaceActive = true;
	}

	void Renderer2D::DrawSpriteShadow(const glm::mat4& transform)
	{
		s_Data.m_ShadowModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(transform));
		RenderCommand::DrawIndexed(s_Data.ShadowSpriteVertexArray);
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
		if (s_ShadowResources.DirectionalLayerActive)
		{
			EndShadowTarget(s_ShadowResources.DirectionalArray, 3);
			s_ShadowResources.DirectionalLayerActive = false;
			return;
		}
		if (s_ShadowResources.PointFaceActive)
		{
			EndShadowTarget(s_ShadowResources.PointCubeArray, 4);
			s_ShadowResources.PointFaceActive = false;
			return;
		}
	}

	void Renderer2D::ApplyAntiAliasing(Framebuffer& sceneFramebuffer, const glm::mat4& viewProjection, int mode)
	{
		if (mode != 1 && mode != 2)
		{
			s_AAHistoryValid = false;
			s_PreviousAAMode = 0;
			return;
		}

		const auto& spec = sceneFramebuffer.GetSpecification();
		if (spec.Width == 0 || spec.Height == 0)
			return;
		const auto resize = [&spec](const Ref<Framebuffer>& framebuffer)
		{
			const auto& current = framebuffer->GetSpecification();
			if (current.Width != spec.Width || current.Height != spec.Height)
				framebuffer->Resize(spec.Width, spec.Height);
		};
		resize(s_Data.AASourceFramebuffer);
		resize(s_Data.AAOutputFramebuffer);
		resize(s_Data.AAHistoryFramebuffer);

		if (s_AAHistoryWidth != spec.Width || s_AAHistoryHeight != spec.Height || s_PreviousAAMode != mode)
		{
			s_AAHistoryWidth = spec.Width;
			s_AAHistoryHeight = spec.Height;
			s_AAHistoryValid = false;
		}
		s_PreviousAAMode = mode;

		sceneFramebuffer.CopyColorAttachmentTo(*s_Data.AASourceFramebuffer);
		s_Data.AASourceFramebuffer->BindColorAttachment(0);
		sceneFramebuffer.BindDepthAttachment(1);
		s_Data.AAHistoryFramebuffer->BindColorAttachment(2);

		s_Data.AntiAliasingShader->Bind();
		s_Data.AntiAliasingShader->SetInt("u_SceneColor", 0);
		s_Data.AntiAliasingShader->SetInt("u_SceneDepth", 1);
		s_Data.AntiAliasingShader->SetInt("u_HistoryColor", 2);
		Renderer2DData::AntiAliasingBufferData aaData{};
		aaData.Settings = glm::vec4(static_cast<float>(mode), mode == 2 && s_AAHistoryValid ? 1.0f : 0.0f,
			1.0f / static_cast<float>(spec.Width), 1.0f / static_cast<float>(spec.Height));
		aaData.InverseViewProjection = glm::inverse(viewProjection);
		aaData.PreviousViewProjection = s_AAHistoryValid ? s_PreviousAAViewProjection : viewProjection;
		s_Data.m_AADataBuffer->SetData(0, sizeof(aaData), &aaData);

		RenderCommand::SetBlend(false);
		RenderCommand::SetDepthTest(false);
		RenderCommand::SetDepthWrite(false);
		s_Data.AAOutputFramebuffer->Bind();
		RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
		s_Data.AAOutputFramebuffer->Unbind();
		s_Data.AAOutputFramebuffer->CopyColorAttachmentTo(sceneFramebuffer);
		if (mode == 2)
		{
			s_Data.AAOutputFramebuffer->CopyColorAttachmentTo(*s_Data.AAHistoryFramebuffer);
			s_AAHistoryValid = true;
			s_PreviousAAViewProjection = viewProjection;
		}
		else
			s_AAHistoryValid = false;

		RenderCommand::SetDepthWrite(true);
		RenderCommand::SetDepthTest(true);
		RenderCommand::SetBlend(true);
	}

	void Renderer2D::ApplySSGI(Framebuffer& sceneFramebuffer, const glm::mat4& viewProjection, const glm::vec3& cameraPosition, bool debugView, const SSGISettings& settings)
	{
		ODC_PROFILE_SCOPE("ApplySSGI");

		const FramebufferSpecification& sceneSpec = sceneFramebuffer.GetSpecification();
		if (sceneSpec.Width == 0 || sceneSpec.Height == 0)
			return;

		const uint32_t traceDivisor = settings.TraceResolutionDivider == 4 || settings.TraceResolutionDivider == 16
			? static_cast<uint32_t>(settings.TraceResolutionDivider) : 8u;
		const uint32_t traceWidth = std::max(1u, (sceneSpec.Width + traceDivisor - 1u) / traceDivisor);
		const uint32_t traceHeight = std::max(1u, (sceneSpec.Height + traceDivisor - 1u) / traceDivisor);
		const auto resizeFullResolution = [&sceneSpec](const Ref<Framebuffer>& framebuffer)
		{
			const auto& spec = framebuffer->GetSpecification();
			if (spec.Width != sceneSpec.Width || spec.Height != sceneSpec.Height)
				framebuffer->Resize(sceneSpec.Width, sceneSpec.Height);
		};
		const auto resizeTraceResolution = [traceWidth, traceHeight](const Ref<Framebuffer>& framebuffer)
		{
			const auto& spec = framebuffer->GetSpecification();
			if (spec.Width != traceWidth || spec.Height != traceHeight)
				framebuffer->Resize(traceWidth, traceHeight);
		};
		resizeFullResolution(s_Data.SSGISourceFramebuffer);
		resizeFullResolution(s_Data.SSGIOutputFramebuffer);
		resizeTraceResolution(s_Data.SSGIRawFramebuffer);
		resizeTraceResolution(s_Data.SSGIFilterFramebufferA);
		resizeTraceResolution(s_Data.SSGIFilterFramebufferB);
		resizeTraceResolution(s_Data.SSGIFirstBounceFramebuffer);
		resizeTraceResolution(s_Data.SSGIHistoryFramebuffer);

		if (s_SSGIHistoryWidth != traceWidth || s_SSGIHistoryHeight != traceHeight)
		{
			s_SSGIHistoryWidth = traceWidth;
			s_SSGIHistoryHeight = traceHeight;
			s_SSGIHistoryValid = false;
		}

		sceneFramebuffer.CopyColorAttachmentTo(*s_Data.SSGISourceFramebuffer);
		s_Data.SSGISourceFramebuffer->BindColorAttachment(0);
		sceneFramebuffer.BindDepthAttachment(1);

		Renderer2DData::SSGIBufferData ssgiData{};
		ssgiData.ViewProjection = viewProjection;
		ssgiData.InverseViewProjection = glm::inverse(viewProjection);
		ssgiData.PreviousViewProjection = s_SSGIHistoryValid ? s_PreviousSSGIViewProjection : viewProjection;
		ssgiData.CameraPositionAndIntensity = glm::vec4(cameraPosition, settings.Intensity);
		ssgiData.Settings = glm::vec4(
			debugView ? 1.0f : 0.0f,
			static_cast<float>(settings.RayCount),
			static_cast<float>(settings.StepCount),
			settings.MinRayLength);
		ssgiData.Parameters = glm::vec4(settings.MaxRayLength, settings.RayLengthScale, settings.BaseThickness, settings.PixelThicknessScale);
		ssgiData.SurfaceParameters = glm::vec4(settings.RayOriginBias, settings.ThicknessDistanceScale, 0.0f, 1.0f);
		ssgiData.BounceParameters.x = glm::clamp(settings.SecondBounceEnergy, 0.0f, 1.0f);
		s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);

		RenderCommand::SetBlend(false);
		RenderCommand::SetDepthTest(false);
		RenderCommand::SetDepthWrite(false);
		s_Data.SSGIShader->Bind();
		s_Data.SSGIShader->SetInt("u_SceneColor", 0);
		s_Data.SSGIShader->SetInt("u_SceneDepth", 1);
		s_Data.SSGIShader->SetInt("u_GIInput", 2);
		s_Data.SSGIShader->SetInt("u_SecondBounceInput", 7);
		s_Data.SSGIShader->SetInt("u_HistoryInput", 8);

		// Trace at the selected reduced resolution. Full-resolution depth/radiance inputs
		// retain accurate hit validation while keeping the ray target substantially smaller.
		ssgiData.SurfaceParameters.z = 0.0f;
		ssgiData.SurfaceParameters.w = 1.0f;
		s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);
		s_Data.SSGIRawFramebuffer->Bind();
		RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
		s_Data.SSGIRawFramebuffer->Unbind();

		if (!debugView)
		{
			const auto filterGI = [&sceneFramebuffer, &ssgiData](Framebuffer& source, Framebuffer& destination, int stepSize)
			{
				ssgiData.SurfaceParameters.z = 1.0f;
				ssgiData.SurfaceParameters.w = static_cast<float>(stepSize);
				s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);
				destination.Bind();
				source.BindColorAttachment(2);
				sceneFramebuffer.BindDepthAttachment(1);
				RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
				destination.Unbind();
			};

			// Two compact edge-aware passes at the low trace resolution.
			filterGI(*s_Data.SSGIRawFramebuffer, *s_Data.SSGIFilterFramebufferA, 1);
			filterGI(*s_Data.SSGIFilterFramebufferA, *s_Data.SSGIFilterFramebufferB, 2);

			// Temporal reprojection with depth rejection and neighborhood clamping.
			ssgiData.SurfaceParameters.z = 4.0f;
			ssgiData.SurfaceParameters.w = s_SSGIHistoryValid ? 1.0f : 0.0f;
			s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);
			s_Data.SSGIFilterFramebufferB->BindColorAttachment(2);
			s_Data.SSGIHistoryFramebuffer->BindColorAttachment(8);
			s_Data.SSGIFirstBounceFramebuffer->Bind();
			RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
			s_Data.SSGIFirstBounceFramebuffer->Unbind();
			s_Data.SSGIFirstBounceFramebuffer->CopyColorAttachmentTo(*s_Data.SSGIHistoryFramebuffer);
			s_SSGIHistoryValid = true;
			s_PreviousSSGIViewProjection = viewProjection;

			if (ssgiData.BounceParameters.x > 0.0f)
			{
				ssgiData.SurfaceParameters.z = 3.0f;
				ssgiData.SurfaceParameters.w = 1.0f;
				s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);
				s_Data.SSGIFirstBounceFramebuffer->BindColorAttachment(2);
				s_Data.SSGIRawFramebuffer->Bind();
				RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
				s_Data.SSGIRawFramebuffer->Unbind();

				filterGI(*s_Data.SSGIRawFramebuffer, *s_Data.SSGIFilterFramebufferA, 1);
				filterGI(*s_Data.SSGIFilterFramebufferA, *s_Data.SSGIFilterFramebufferB, 2);
			}
		}

		// Full-resolution, depth-aware upsample and composition.
		ssgiData.SurfaceParameters.z = 2.0f;
		ssgiData.SurfaceParameters.w = 1.0f;
		s_Data.m_SSGIDataBuffer->SetData(0, sizeof(ssgiData), &ssgiData);
		s_Data.SSGIOutputFramebuffer->Bind();
		s_Data.SSGISourceFramebuffer->BindColorAttachment(0);
		(debugView ? s_Data.SSGIRawFramebuffer : s_Data.SSGIFirstBounceFramebuffer)->BindColorAttachment(2);
		if (!debugView)
			s_Data.SSGIFilterFramebufferB->BindColorAttachment(7);
		RenderCommand::DrawIndexed(s_Data.SSGIVertexArray);
		s_Data.SSGIOutputFramebuffer->Unbind();
		s_Data.SSGIOutputFramebuffer->CopyColorAttachmentTo(sceneFramebuffer);
		RenderCommand::SetDepthWrite(true);
		RenderCommand::SetDepthTest(true);
		RenderCommand::SetBlend(true);
	}
	void Renderer2D::Flush()
	{
		if (!s_Data.SpriteIndexCount)
			return;

		const uint32_t dataSize = static_cast<uint32_t>(reinterpret_cast<uint8_t*>(s_Data.SpriteVertexBufferPtr)
			- reinterpret_cast<uint8_t*>(s_Data.SpriteVertexBufferBase));
		s_Data.vertexBuffer->SetData(s_Data.SpriteVertexBufferBase, dataSize);

		for (uint32_t i = 0; i < s_Data.TextureSlotIndex; ++i)
			s_Data.TextureSlots[i]->Bind(0);
		(s_Data.NormalMapSlot ? s_Data.NormalMapSlot : s_Data.defaultNormalTexture)->Bind(1);
		(s_Data.ORMMapSlot ? s_Data.ORMMapSlot : s_Data.defaultORMTexture)->Bind(2);

		BindPBRShaderForRendering();
		const glm::mat4 identity(1.0f);
		s_Data.m_ModelBuffer->SetData(0, sizeof(glm::mat4), glm::value_ptr(identity));
		RenderCommand::DrawIndexed(s_Data.quadVertexArray, s_Data.SpriteIndexCount);
		s_Data.Stats.DrawCalls++;
	}

	void Renderer2D::NextBatch()
	{
		Flush();
		StartBatch();
	}

	void Renderer2D::StartBatch()
	{
		s_Data.SpriteIndexCount = 0;
		s_Data.SpriteVertexBufferPtr = s_Data.SpriteVertexBufferBase;
		s_Data.TextureSlotIndex = 1;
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

	void Odysseus::Renderer2D::DrawPointLight(const glm::vec3& position, const glm::vec3& color, float intensity, bool useTemperature, int temperature, int entityID)
	{
		(void)entityID;
		if (s_Data.Lights.Counts.x >= static_cast<int>(Renderer2DData::MaxLights))
		{
			ODC_CORE_WARN("Point light limit ({0}) reached; additional lights are ignored", Renderer2DData::MaxLights);
			return;
		}

		const size_t index = static_cast<size_t>(s_Data.Lights.Counts.x++);
		s_Data.Lights.PointPositions[index] = glm::vec4(position, intensity);
		s_Data.Lights.PointColors[index] = glm::vec4(color, 1.0f);
		s_Data.Lights.PointTemperatureAndMode[index] = glm::ivec4(temperature, useTemperature ? 1 : 0, 0, 0);
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
	}

	void Odysseus::Renderer2D::DrawDirectionalLight(const glm::vec3& direction, const glm::vec3& color, float intensity, bool useTemperature, int temperature, int entityID)
	{
		(void)entityID;
		if (s_Data.Lights.Counts.y >= static_cast<int>(Renderer2DData::MaxLights))
		{
			ODC_CORE_WARN("Directional light limit ({0}) reached; additional lights are ignored", Renderer2DData::MaxLights);
			return;
		}

		const size_t index = static_cast<size_t>(s_Data.Lights.Counts.y++);
		s_Data.Lights.DirectionalDirections[index] = glm::vec4(direction, intensity);
		s_Data.Lights.DirectionalColors[index] = glm::vec4(color, 1.0f);
		s_Data.Lights.DirectionalTemperatureAndMode[index] = glm::ivec4(temperature, useTemperature ? 1 : 0, 0, 0);
		s_Data.m_LightBuffer->SetData(0, sizeof(Renderer2DData::LightBufferData), &s_Data.Lights);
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
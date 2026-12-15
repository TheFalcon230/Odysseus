#include "odcpch.h"
#include "Scene.h"

#include "Odysseus/Renderer/Renderer2D.h"
#include "Components.h"
#include "Entity.h"

namespace Odysseus
{

	Scene::Scene()
	{
		defaultAlbedoTexture = Texture2D::Create("assets/textures/DefaultWhite.png");
		defaultNormalTexture = Texture2D::Create("assets/textures/DefaultNormal.png");
		defaultORMTexture = Texture2D::Create("assets/textures/DefaultWhite.png");
	}

	Scene::~Scene()
	{

	}

	Object Scene::CreateObject(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		tag.Tag = name.empty() ? "Entity" : name;
		return entity;
	}

	Object Scene::CreateSquare(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<SpriteRendererComponent>(glm::vec4(1.0f), defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture);
		tag.Tag = name.empty() ? "Entity" : name;
		return entity;
	}

	Object Scene::CreateCube(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<CubeRendererComponent>(glm::vec4(1.0f));
		tag.Tag = name.empty() ? "Entity" : name;
		return entity;
	}

	Object Scene::CreatePointLight(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<PointLightComponent>(1.0f, glm::vec4(1.0f));
		tag.Tag = name.empty() ? "Point Light" : name;
		return entity;
	}

	Object Scene::CreateDirectionalLight(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<DirectionalLightComponent>(1.0f, glm::vec4(1.0f));
		tag.Tag = name.empty() ? "Directional Light" : name;
		return entity;
	}

	Object Scene::CreateSphere(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<SphereRendererComponent>(glm::vec4(1.0f), defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture);
		tag.Tag = name.empty() ? "Sphere Mesh" : name;
		return entity;
	}

	Object Scene::CreateMesh(std::string filePath, std::string name)
	{
		auto mesh = Asset::BatchLoader::Load(filePath);
		if (!mesh)
			return {};

		if (name.empty())
			name = std::filesystem::path(filePath).stem().string();

		Object object = CreateObject(name);
		auto& meshRenderer = object.AddComponent<MeshRendererComponent>();
		meshRenderer.MeshPath = std::move(filePath);
		meshRenderer.Mesh = std::move(mesh);
		return object;
	}

	void Scene::DestroyObject(Object object)
	{
		registry.destroy(object);
	}

	Object Scene::GetMainCamera()
	{
		auto view = registry.view<CameraComponent>();
		for (auto object : view)
		{
			const 	auto& cameraComponent = view.get<CameraComponent>(object);
			if (cameraComponent.bIsMainCamera)
			{
				return Object{ object, this };
			}
		}
		ODC_CORE_ERROR("Error: no main camera found!");
		return {};
	}

	void Scene::RenderShadowPass()
	{
		auto directionalLights = registry.view<TransformComponent, DirectionalLightComponent>();
		auto meshes = registry.view<TransformComponent, MeshRendererComponent>();
		if (directionalLights.begin() == directionalLights.end() || meshes.begin() == meshes.end())
			return;

		glm::vec3 boundsMin(std::numeric_limits<float>::max());
		glm::vec3 boundsMax(std::numeric_limits<float>::lowest());
		bool hasMeshBounds = false;
		for (auto entity : meshes)
		{
			const auto [transform, meshRenderer] = meshes.get<TransformComponent, MeshRendererComponent>(entity);
			if (!meshRenderer.Mesh)
				continue;

			const Asset::MeshData& meshData = meshRenderer.Mesh->GetMeshData();
			for (const Asset::VertexPosition& vertex : meshData.vertices)
			{
				const glm::vec3 worldPosition = glm::vec3(transform.Transform() * glm::vec4(vertex.pos, 1.0f));
				boundsMin = glm::min(boundsMin, worldPosition);
				boundsMax = glm::max(boundsMax, worldPosition);
				hasMeshBounds = true;
			}
		}
		if (!hasMeshBounds)
			return;

		const auto [lightTransform, light] = directionalLights.get<TransformComponent, DirectionalLightComponent>(*directionalLights.begin());
		(void)light;
		const glm::vec3 lightDirection = glm::normalize(glm::quat(lightTransform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f));
		const glm::vec3 center = (boundsMin + boundsMax) * 0.5f;
		const float radius = std::max(glm::length(boundsMax - boundsMin) * 0.5f, 1.0f);
		const glm::vec3 up = std::abs(glm::dot(lightDirection, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f
			? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
		const glm::mat4 lightView = glm::lookAt(center - lightDirection * (radius + 10.0f), center, up);
		const glm::mat4 lightProjection = glm::ortho(-radius, radius, -radius, radius, 0.1f, radius * 2.0f + 20.0f);
		const glm::mat4 lightViewProjection = lightProjection * lightView;

		Renderer2D::BeginShadowPass(lightViewProjection, 0);
		for (auto entity : meshes)
		{
			const auto [transform, meshRenderer] = meshes.get<TransformComponent, MeshRendererComponent>(entity);
			Renderer2D::DrawMeshShadow(transform.Transform(), meshRenderer, (int)entity);
		}
		Renderer2D::EndShadowPass();
	}

	void Scene::UpdateRuntime(Timestep time)
	{
		// Update scripts
		{
			registry.view<NativeScriptComponent>().each([=](auto entity, NativeScriptComponent& nsc)
			{
				//TODO: Move to Scene::OnPlay
				if (!nsc.Instance)
				{
					nsc.Instance = nsc.InstanciateScript();
					nsc.Instance->object = Object{ entity, this };
					nsc.Instance->Start();
				}
			nsc.Instance->Update(time);
			});
		}


		//Get all the cameras in the scene
		Camera* mainCamera = nullptr;
		glm::mat4 cameraTransform;
		{
			auto group = registry.group<TransformComponent, CameraComponent>();
			for (auto entity : group)
			{
				auto [transform, camera] = group.get<TransformComponent, CameraComponent>(entity);
				if (camera.bIsMainCamera)
				{
					mainCamera = &camera.Camera;
					cameraTransform = transform.Transform();
					break;
				}
			}
		}


		//Render sprites
		if (mainCamera)
		{
			Renderer2D::BeginScene(*mainCamera, cameraTransform);

			auto PointLightView = registry.view<TransformComponent, PointLightComponent>();
			for (auto entity : PointLightView)
			{
				auto [transform, light] = PointLightView.get<TransformComponent, PointLightComponent>(entity);
				Renderer2D::DrawPointLight(transform.Position, glm::vec3(light.Color), light.Intensity);
			}

			auto DirectionalLightView = registry.view<TransformComponent, DirectionalLightComponent>();
			for (auto entity : DirectionalLightView)
			{
				auto [transform, light] = DirectionalLightView.get<TransformComponent, DirectionalLightComponent>(entity);
				const glm::vec3 direction = glm::quat(transform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
				Renderer2D::DrawDirectionalLight(direction, glm::vec3(light.Color), light.Intensity);
			}

			RenderShadowPass();

			auto SpriteView = registry.view<TransformComponent, SpriteRendererComponent>();
			for (auto entity : SpriteView)
			{
				auto [transform, sprite] = SpriteView.get<TransformComponent, SpriteRendererComponent>(entity);
				Renderer2D::DrawSprite(transform.Transform(), sprite, (int)entity);
			}

			auto CubeView = registry.view<TransformComponent, CubeRendererComponent>();
			for (auto entity : CubeView)
			{
				auto [transform, cube] = CubeView.get<TransformComponent, CubeRendererComponent>(entity);
				Renderer2D::DrawCube(transform.Transform(), cube.Color, (int)entity);
			}

			auto SphereView = registry.view<TransformComponent, SphereRendererComponent>();
			for (auto entity : SphereView)
			{
				auto [transform, sphere] = SphereView.get<TransformComponent, SphereRendererComponent>(entity);
				Renderer2D::DrawSphere(transform.Transform(), sphere, (int)entity);
			}

			auto MeshView = registry.view<TransformComponent, MeshRendererComponent>();
			for (auto entity : MeshView)
			{
				auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
				Renderer2D::DrawMesh(transform.Transform(), mesh, (int)entity);
			}

			Renderer2D::EndScene();
		}
	}

	void Scene::UpdateEditor(Timestep time, EditorCamera& camera)
	{
		Renderer2D::BeginScene(camera);

		auto PointLightView = registry.view<TransformComponent, PointLightComponent>();
		for (auto entity : PointLightView)
		{
			auto [transform, light] = PointLightView.get<TransformComponent, PointLightComponent>(entity);
			Renderer2D::DrawPointLight(transform.Position, glm::vec3(light.Color), light.Intensity);
		}

		auto DirectionalLightView = registry.view<TransformComponent, DirectionalLightComponent>();
		for (auto entity : DirectionalLightView)
		{
			auto [transform, light] = DirectionalLightView.get<TransformComponent, DirectionalLightComponent>(entity);
			const glm::vec3 direction = glm::quat(transform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
			Renderer2D::DrawDirectionalLight(direction, glm::vec3(light.Color), light.Intensity);
		}

		RenderShadowPass();

		auto SpriteView = registry.view<TransformComponent, SpriteRendererComponent>();
		for (auto entity : SpriteView)
		{
			auto [transform, sprite] = SpriteView.get<TransformComponent, SpriteRendererComponent>(entity);
			Renderer2D::DrawSprite(transform.Transform(), sprite, (int)entity);
		}

		auto CubeView = registry.view<TransformComponent, CubeRendererComponent>();
		for (auto entity : CubeView)
		{
			auto [transform, cube] = CubeView.get<TransformComponent, CubeRendererComponent>(entity);
			Renderer2D::DrawCube(transform.Transform(), cube.Color, (int)entity);
		}

		auto SphereView = registry.view<TransformComponent, SphereRendererComponent>();
		for (auto entity : SphereView)
		{
			auto [transform, sphere] = SphereView.get<TransformComponent, SphereRendererComponent>(entity);
			Renderer2D::DrawSphere(transform.Transform(), sphere, (int)entity);
		}

		auto MeshView = registry.view<TransformComponent, MeshRendererComponent>();
		for (auto entity : MeshView)
		{
			auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
			Renderer2D::DrawMesh(transform.Transform(), mesh, (int)entity);
		}

		Renderer2D::EndScene();
	}

	void Scene::OnViewportResize(uint32_t newWidth, uint32_t newHeight)
	{
		viewportWidth = newWidth;
		viewportHeight = newHeight;
		auto view = registry.view<CameraComponent>();
		for (auto entity : view)
		{
			auto& camera = view.get<CameraComponent>(entity);
			if (!camera.bHasFixedAspectRatio)
			{
				camera.Camera.SetViewportSize(newWidth, newHeight);
			}
		}
	}

	template<typename T>
	void Scene::OnComponentAdded(Object object, T& component)
	{
		static_assert(sizeof(T) == 0);
	}

	template<>
	void Scene::OnComponentAdded<TransformComponent>(Object object, TransformComponent& component)
	{

	}

	template<>
	void Scene::OnComponentAdded<SpriteRendererComponent>(Object object, SpriteRendererComponent& component)
	{

	}

	template<>
	void Scene::OnComponentAdded<NativeScriptComponent>(Object object, NativeScriptComponent& component)
	{

	}

	template<>
	void Scene::OnComponentAdded<TagComponent>(Object object, TagComponent& component)
	{

	}

	template<>
	void Scene::OnComponentAdded<CameraComponent>(Object object, CameraComponent& component)
	{
		if (viewportWidth > 0 && viewportHeight > 0)
			component.Camera.SetViewportSize(viewportWidth, viewportHeight);
	}
}

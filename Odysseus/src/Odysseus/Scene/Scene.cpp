#include "odcpch.h"
#include "Scene.h"

#include "Odysseus/Renderer/Renderer2D.h"
#include "Odysseus/Renderer/Phaos.h"
#include "Components.h"
#include "Entity.h"

namespace Odysseus
{
	namespace
	{
		bool IsShadowCasterVisible(const glm::mat4& lightViewProjection, const glm::mat4& model,
			const glm::vec3& localMin, const glm::vec3& localMax)
		{
			glm::vec4 clipCorners[8];
			int index = 0;
			for (int x = 0; x < 2; ++x)
				for (int y = 0; y < 2; ++y)
					for (int z = 0; z < 2; ++z)
					{
						const glm::vec3 corner(
							x ? localMax.x : localMin.x,
							y ? localMax.y : localMin.y,
							z ? localMax.z : localMin.z);
						clipCorners[index++] = lightViewProjection * model * glm::vec4(corner, 1.0f);
					}

			const auto allOutside = [&clipCorners](auto predicate)
			{
				for (const glm::vec4& corner : clipCorners)
					if (!predicate(corner))
						return false;
				return true;
			};
			return !(
				allOutside([](const glm::vec4& p) { return p.x < -p.w; }) ||
				allOutside([](const glm::vec4& p) { return p.x > p.w; }) ||
				allOutside([](const glm::vec4& p) { return p.y < -p.w; }) ||
				allOutside([](const glm::vec4& p) { return p.y > p.w; }) ||
				allOutside([](const glm::vec4& p) { return p.z < -p.w; }) ||
				allOutside([](const glm::vec4& p) { return p.z > p.w; }));
		}
	}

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

	Object Scene::CreateSprite(std::string name)
	{
		Object entity = { registry.create(), this };
		entity.AddComponent<TransformComponent>(glm::vec3(0.0f));
		auto& tag = entity.AddComponent<TagComponent>(name);
		entity.AddComponent<SpriteRendererComponent>(glm::vec4(1.0f), defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture);
		tag.Tag = name.empty() ? "Sprite" : name;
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

	void Scene::RenderShadowPass(const glm::mat4& cameraProjection, const glm::mat4& cameraView, float cameraFarClip)
	{
		auto directionalLights = registry.view<TransformComponent, DirectionalLightComponent>();
		auto sprites = registry.view<TransformComponent, SpriteRendererComponent>();
		auto meshes = registry.view<TransformComponent, MeshRendererComponent>();
		if (directionalLights.begin() == directionalLights.end())
			return;

		// Extract the camera frustum corners and retain the near/far ray pairs for cascade slicing.
		const glm::mat4 inverseProjection = glm::inverse(cameraProjection);
		const glm::mat4 inverseView = glm::inverse(cameraView);
		std::vector<glm::vec3> cameraFrustumCorners;
		cameraFrustumCorners.reserve(8);
		float cameraNearDistance = 0.1f;
		float projectionFarDistance = cameraFarClip;

		for (int x = -1; x <= 1; x += 2)
		{
			for (int y = -1; y <= 1; y += 2)
			{
				glm::vec4 nearCorner = inverseProjection * glm::vec4(static_cast<float>(x), static_cast<float>(y), -1.0f, 1.0f);
				glm::vec4 farCorner = inverseProjection * glm::vec4(static_cast<float>(x), static_cast<float>(y), 1.0f, 1.0f);
				nearCorner /= nearCorner.w;
				farCorner /= farCorner.w;

				const float nearDistance = -nearCorner.z;
				const float farDistance = -farCorner.z;
				if (cameraFrustumCorners.empty())
					cameraNearDistance = std::max(nearDistance, 0.01f);
				const float targetDistance = glm::clamp(cameraFarClip, nearDistance, farDistance);
				const float distanceRange = std::max(farDistance - nearDistance, 0.001f);
				farCorner = glm::mix(nearCorner, farCorner, glm::clamp((targetDistance - nearDistance) / distanceRange, 0.0f, 1.0f));
				projectionFarDistance = std::min(projectionFarDistance, -farCorner.z);

				const glm::vec4 nearWorld = inverseView * nearCorner;
				const glm::vec4 farWorld = inverseView * farCorner;
				cameraFrustumCorners.emplace_back(glm::vec3(nearWorld) / nearWorld.w);
				cameraFrustumCorners.emplace_back(glm::vec3(farWorld) / farWorld.w);
			}
		}

		const auto [lightTransform, light] = directionalLights.get<TransformComponent, DirectionalLightComponent>(*directionalLights.begin());
		(void)light;
		const glm::vec3 lightDirection = glm::normalize(glm::quat(lightTransform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f));
		const glm::vec3 lightUpHint = std::abs(glm::dot(lightDirection, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f
			? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

		constexpr int cascadeCount = static_cast<int>(Renderer2D::DirectionalShadowCascadeCount);
		constexpr float cascadeSplitLambda = 0.65f;
		const float effectiveFarDistance = std::max(std::min(projectionFarDistance, cameraFarClip), cameraNearDistance + 0.01f);
		std::array<float, cascadeCount> cascadeFarDistances{};
		for (int cascade = 0; cascade < cascadeCount; ++cascade)
		{
			const float fraction = static_cast<float>(cascade + 1) / static_cast<float>(cascadeCount);
			const float logarithmic = cameraNearDistance * std::pow(effectiveFarDistance / cameraNearDistance, fraction);
			const float uniform = cameraNearDistance + (effectiveFarDistance - cameraNearDistance) * fraction;
			cascadeFarDistances[cascade] = glm::mix(uniform, logarithmic, cascadeSplitLambda);
		}

		const uint32_t shadowMapResolution = Renderer2D::GetDirectionalShadowResolution();
		auto renderCascade = [&](int cascadeIndex, float cascadeNearDistance, float cascadeFarDistance)
		{
			std::vector<glm::vec3> frustumCorners;
			frustumCorners.reserve(8);
			for (size_t corner = 0; corner < cameraFrustumCorners.size(); corner += 2)
			{
				const glm::vec3& nearWorld = cameraFrustumCorners[corner];
				const glm::vec3& farWorld = cameraFrustumCorners[corner + 1];
				const float nearDistance = -(cameraView * glm::vec4(nearWorld, 1.0f)).z;
				const float farDistance = -(cameraView * glm::vec4(farWorld, 1.0f)).z;
				const float distanceRange = std::max(farDistance - nearDistance, 0.001f);
				const float nearFraction = glm::clamp((cascadeNearDistance - nearDistance) / distanceRange, 0.0f, 1.0f);
				const float farFraction = glm::clamp((cascadeFarDistance - nearDistance) / distanceRange, 0.0f, 1.0f);
				frustumCorners.emplace_back(glm::mix(nearWorld, farWorld, nearFraction));
				frustumCorners.emplace_back(glm::mix(nearWorld, farWorld, farFraction));
			}

			glm::vec3 center(0.0f);
			for (const glm::vec3& corner : frustumCorners)
				center += corner;
			center /= static_cast<float>(frustumCorners.size());

			const glm::vec3 lightRight = glm::normalize(glm::cross(lightDirection, lightUpHint));
			const glm::vec3 lightUp = glm::normalize(glm::cross(lightRight, lightDirection));
			float projectionRadius = 0.5f;
			for (const glm::vec3& corner : frustumCorners)
				projectionRadius = std::max(projectionRadius, glm::length(corner - center));
			projectionRadius *= 1.01f;

			const float worldUnitsPerTexel = projectionRadius * 2.0f / static_cast<float>(shadowMapResolution);
			const float centerLightX = glm::dot(center, lightRight);
			const float centerLightY = glm::dot(center, lightUp);
			const float snappedLightX = std::round(centerLightX / worldUnitsPerTexel) * worldUnitsPerTexel;
			const float snappedLightY = std::round(centerLightY / worldUnitsPerTexel) * worldUnitsPerTexel;
			const glm::vec3 shadowCenter = lightRight * snappedLightX
				+ lightUp * snappedLightY
				+ lightDirection * glm::dot(center, lightDirection);
			const float lightViewDistance = projectionRadius + 1000.0f;
			const glm::mat4 lightView = glm::lookAt(shadowCenter - lightDirection * lightViewDistance, shadowCenter, lightUpHint);

			// Fit depth to this cascade and its intersecting casters.
		float minZ = std::numeric_limits<float>::max();
		float maxZ = std::numeric_limits<float>::lowest();

		for (const glm::vec3& corner : frustumCorners)
		{
			const float z = (lightView * glm::vec4(corner, 1.0f)).z;
			minZ = std::min(minZ, z);
			maxZ = std::max(maxZ, z);
		}

		const float frustumMinX = snappedLightX - projectionRadius;
		const float frustumMaxX = snappedLightX + projectionRadius;
		const float frustumMinY = snappedLightY - projectionRadius;
		const float frustumMaxY = snappedLightY + projectionRadius;
		auto includeCasterDepth = [&](const glm::mat4& model, const glm::vec3& localMin, const glm::vec3& localMax) -> bool
		{
			float casterMinX = std::numeric_limits<float>::max();
			float casterMaxX = std::numeric_limits<float>::lowest();
			float casterMinY = std::numeric_limits<float>::max();
			float casterMaxY = std::numeric_limits<float>::lowest();
			glm::vec3 worldCorners[8];
			int cornerIndex = 0;

			for (int x = 0; x < 2; ++x)
			{
				for (int y = 0; y < 2; ++y)
				{
					for (int z = 0; z < 2; ++z)
					{
						const glm::vec3 localCorner(
							x == 0 ? localMin.x : localMax.x,
							y == 0 ? localMin.y : localMax.y,
							z == 0 ? localMin.z : localMax.z);
						worldCorners[cornerIndex] = glm::vec3(model * glm::vec4(localCorner, 1.0f));
						casterMinX = std::min(casterMinX, glm::dot(worldCorners[cornerIndex], lightRight));
						casterMaxX = std::max(casterMaxX, glm::dot(worldCorners[cornerIndex], lightRight));
						casterMinY = std::min(casterMinY, glm::dot(worldCorners[cornerIndex], lightUp));
						casterMaxY = std::max(casterMaxY, glm::dot(worldCorners[cornerIndex], lightUp));
						++cornerIndex;
					}
				}
			}

			if (casterMaxX < frustumMinX || casterMinX > frustumMaxX
				|| casterMaxY < frustumMinY || casterMinY > frustumMaxY)
				return false;

			for (const glm::vec3& worldCorner : worldCorners)
			{
				const float viewZ = (lightView * glm::vec4(worldCorner, 1.0f)).z;
				minZ = std::min(minZ, viewZ);
				maxZ = std::max(maxZ, viewZ);
			}
			return true;
		};

		std::vector<entt::entity> visibleMeshEntities;
		std::vector<entt::entity> visibleSpriteEntities;
		visibleMeshEntities.reserve(meshes.size_hint());
		visibleSpriteEntities.reserve(sprites.size_hint());

		for (auto entity : meshes)
		{
			const auto [transform, meshRenderer] = meshes.get<TransformComponent, MeshRendererComponent>(entity);
			if (meshRenderer.Mesh)
			{
				const Asset::LocalBounds& bounds = meshRenderer.Mesh->GetLocalBounds();
				if (includeCasterDepth(transform.Transform(), bounds.Min, bounds.Max))
					visibleMeshEntities.emplace_back(entity);
			}
		}
		for (auto entity : sprites)
		{
			const auto [transform, sprite] = sprites.get<TransformComponent, SpriteRendererComponent>(entity);
			(void)sprite;
			if (includeCasterDepth(transform.Transform(), glm::vec3(-0.5f, -0.5f, 0.0f), glm::vec3(0.5f, 0.5f, 0.0f)))
				visibleSpriteEntities.emplace_back(entity);
		}
		constexpr float zMargin = 1.0f;
		const float zRange = std::max(maxZ - minZ, 0.001f);
		const float nearPlane = glm::max(0.1f, -maxZ - zMargin);
		const float farPlane = glm::max(nearPlane + zRange * 0.001f, -minZ + zMargin);

		const glm::mat4 lightProjection = glm::ortho(
			-projectionRadius, projectionRadius,
			-projectionRadius, projectionRadius,
			nearPlane, farPlane
		);
		const glm::mat4 lightViewProjection = lightProjection * lightView;

		Renderer2D::BeginShadowPass(lightViewProjection, 0, farPlane - nearPlane, shadowMapResolution, worldUnitsPerTexel, cascadeIndex, cascadeFarDistance);
		for (auto entity : visibleSpriteEntities)
		{
			const auto [transform, sprite] = sprites.get<TransformComponent, SpriteRendererComponent>(entity);
			(void)sprite;
			Renderer2D::DrawSpriteShadow(transform.Transform());
		}
		for (auto entity : visibleMeshEntities)
		{
			const auto [transform, meshRenderer] = meshes.get<TransformComponent, MeshRendererComponent>(entity);
			Renderer2D::DrawMeshShadow(transform.Transform(), meshRenderer, static_cast<int>(entity));
		}
		Renderer2D::EndShadowPass();
		};

		float cascadeNearDistance = cameraNearDistance;
		for (int cascade = 0; cascade < cascadeCount; ++cascade)
		{
			const float cascadeInterval = cascadeFarDistances[cascade] - cascadeNearDistance;
			const float previousInterval = cascade == 0
				? cascadeInterval
				: cascadeNearDistance - (cascade == 1 ? cameraNearDistance : cascadeFarDistances[cascade - 2]);
			const float nextInterval = cascade + 1 < cascadeCount
				? cascadeFarDistances[cascade + 1] - cascadeFarDistances[cascade]
				: cascadeInterval;

			// Render a small shared depth range so the shader can cross-fade
			// between cascades instead of exposing a hard split boundary.
			const float nearOverlap = cascade > 0
				? std::min(previousInterval, cascadeInterval) * 0.05f : 0.0f;
			const float farOverlap = cascade + 1 < cascadeCount
				? std::min(cascadeInterval, nextInterval) * 0.05f : 0.0f;
			const float expandedNear = std::max(cameraNearDistance, cascadeNearDistance - nearOverlap);
			const float expandedFar = std::min(effectiveFarDistance, cascadeFarDistances[cascade] + farOverlap);

			renderCascade(cascade, expandedNear, expandedFar);
			cascadeNearDistance = cascadeFarDistances[cascade];
		}
	}

	void Scene::RenderPointShadowPass(float cameraFarClip)
	{
		auto pointLights = registry.view<TransformComponent, PointLightComponent>();
		if (pointLights.begin() == pointLights.end())
			return;

		const float pointShadowFarPlane = std::max(cameraFarClip, 0.11f);
		constexpr uint32_t pointShadowResolution = 1024;
		const glm::mat4 pointProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, pointShadowFarPlane);
		const glm::vec3 faceDirections[6] = {
			glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f),
			glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f),
			glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f)
		};
		const glm::vec3 faceUps[6] = {
			glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f),
			glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f),
			glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)
		};
		auto sprites = registry.view<TransformComponent, SpriteRendererComponent>();
		auto meshes = registry.view<TransformComponent, MeshRendererComponent>();
		int pointLightIndex = 0;
		for (auto lightEntity : pointLights)
		{
			if (pointLightIndex >= static_cast<int>(Renderer2D::MaxPointLights))
				break;

			const auto [lightTransform, pointLight] = pointLights.get<TransformComponent, PointLightComponent>(lightEntity);
			(void)pointLight;
			const glm::vec3 lightPosition = lightTransform.Position;
			for (uint32_t face = 0; face < 6; ++face)
			{
				const glm::mat4 faceView = glm::lookAt(lightPosition, lightPosition + faceDirections[face], faceUps[face]);
				const glm::mat4 faceViewProjection = pointProjection * faceView;
				Renderer2D::BeginPointShadowFace(faceViewProjection, lightPosition, pointShadowFarPlane, pointLightIndex, face, pointShadowResolution);

				// Use the same conservative world-bounds test for point faces as for
				// directional cascades, avoiding submissions outside this face frustum.
				for (auto entity : sprites)
				{
					const auto [transform, sprite] = sprites.get<TransformComponent, SpriteRendererComponent>(entity);
					(void)sprite;
					const glm::mat4 model = transform.Transform();
					if (IsShadowCasterVisible(faceViewProjection, model,
						glm::vec3(-0.5f, -0.5f, 0.0f), glm::vec3(0.5f, 0.5f, 0.0f)))
						Renderer2D::DrawSpriteShadow(model);
				}
				for (auto entity : meshes)
				{
					const auto [transform, meshRenderer] = meshes.get<TransformComponent, MeshRendererComponent>(entity);
					if (!meshRenderer.Mesh)
						continue;
					const glm::mat4 model = transform.Transform();
					const Asset::LocalBounds& bounds = meshRenderer.Mesh->GetLocalBounds();
					if (IsShadowCasterVisible(faceViewProjection, model, bounds.Min, bounds.Max))
						Renderer2D::DrawMeshShadow(model, meshRenderer, static_cast<int>(entity));
				}
				Renderer2D::EndShadowPass();
			}
			++pointLightIndex;
		}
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
		float mainCameraFarClip = 0.0f;
		TransformComponent* mainCameraTransform = nullptr;
		glm::mat4 cameraTransform;
		{
			auto group = registry.group<TransformComponent, CameraComponent>();
			for (auto entity : group)
			{
				auto [transform, camera] = group.get<TransformComponent, CameraComponent>(entity);
				if (camera.bIsMainCamera)
				{
					mainCamera = &camera.Camera;
					mainCameraFarClip = camera.Camera.GetProjectionType() == SceneCamera::EProjectionType::Perspective
						? camera.Camera.GetPerspectiveFarClip() : camera.Camera.GetOrthographicFarClip();
					cameraTransform = transform.Transform();
					mainCameraTransform = &transform;
					break;
				}
			}
		}


		//Render sprites
		if (mainCamera)
		{

			// 1. Shadow/depth pass
			Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Shadow);
			RenderShadowPass(mainCamera->GetProjection(), glm::inverse(cameraTransform), mainCameraFarClip);
			RenderPointShadowPass(mainCameraFarClip);
			Renderer2D::EndRenderPass(Renderer2D::RenderPass::Shadow);

			// 2. Geometry pass
			Renderer2D::BeginScene(*mainCamera, cameraTransform);
			Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Geometry);

			auto PointLightView = registry.view<TransformComponent, PointLightComponent>();
			for (auto entity : PointLightView)
			{
				auto [transform, light] = PointLightView.get<TransformComponent, PointLightComponent>(entity);
				Renderer2D::DrawPointLight(transform.Position, glm::vec3(light.Color), light.Intensity, light.bUseTemperature, light.Temperature, -1);
			}

			glm::vec3 skySunDirection = glm::normalize(glm::vec3(0.35f, 0.82f, 0.25f));
auto DirectionalLightView = registry.view<TransformComponent, DirectionalLightComponent>();
			bool hasSkySunDirection = false;
			for (auto entity : DirectionalLightView)
			{
				auto [transform, light] = DirectionalLightView.get<TransformComponent, DirectionalLightComponent>(entity);
				const glm::vec3 direction = glm::quat(transform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
				if (!hasSkySunDirection)
				{
					skySunDirection = glm::normalize(-direction);
					hasSkySunDirection = true;
				}
				Renderer2D::DrawDirectionalLight(direction, glm::vec3(light.Color), light.Intensity, light.bUseTemperature, light.Temperature, -1);
			}
			Renderer2D::DrawSkyAtmosphere(skySunDirection);

			auto MeshView = registry.view<TransformComponent, MeshRendererComponent>();

			Phaos::BeginFrame(mainCameraTransform->Position);
			for (auto entity : MeshView)
			{
				auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
				Renderer2D::PrepareMesh(mesh, static_cast<int>(entity));
				Phaos::SubmitMesh(static_cast<uint32_t>(entity), transform.Transform(), mesh);
			}
			Phaos::FinalizeScene();
			Phaos::UpdateDirectLighting();
			Phaos::UpdateIndirectLighting(2);
			Phaos::EndFrame();
			// Match the editor path: bind the active clipmap before PBR mesh draws.
			Phaos::BindForRendering(.35f, true);

			for (auto entity : MeshView)
			{
				auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
				Renderer2D::DrawMesh(transform.Transform(), mesh, (int)entity);
			}

			// 3. Lighting pass (PBR forward pass in the current renderer)
			Renderer2D::EndRenderPass(Renderer2D::RenderPass::Geometry);
			Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Lighting);
			Renderer2D::EndRenderPass(Renderer2D::RenderPass::Lighting);

			// 4. Transparent/effects pass
			Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Transparent);
			Renderer2D::EndRenderPass(Renderer2D::RenderPass::Transparent);

			Renderer2D::EndScene();
		}
	}

	void Scene::UpdateEditor(Timestep time, EditorCamera& camera)
	{
		ODC_PROFILE_SCOPE("Update scene editor");


		// 1. Shadow/depth pass
		Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Shadow);
		RenderShadowPass(camera.GetProjection(), camera.GetViewMatrix(), camera.GetFarClip());
		RenderPointShadowPass(camera.GetFarClip());
		Renderer2D::EndRenderPass(Renderer2D::RenderPass::Shadow);

		

		// 2. Geometry pass
		Renderer2D::BeginScene(camera);
		Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Geometry);


		auto PointLightView = registry.view<TransformComponent, PointLightComponent>();
		for (auto entity : PointLightView)
		{
			auto [transform, light] = PointLightView.get<TransformComponent, PointLightComponent>(entity);
			Renderer2D::DrawPointLight(transform.Position, glm::vec3(light.Color), light.Intensity, light.bUseTemperature, light.Temperature, -1);
		}

		glm::vec3 skySunDirection = glm::normalize(glm::vec3(0.35f, 0.82f, 0.25f));
auto DirectionalLightView = registry.view<TransformComponent, DirectionalLightComponent>();
		bool hasSkySunDirection = false;
		for (auto entity : DirectionalLightView)
		{
			auto [transform, light] = DirectionalLightView.get<TransformComponent, DirectionalLightComponent>(entity);
			const glm::vec3 direction = glm::quat(transform.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
			if (!hasSkySunDirection)
			{
				skySunDirection = glm::normalize(-direction);
				hasSkySunDirection = true;
			}
			Renderer2D::DrawDirectionalLight(direction, glm::vec3(light.Color), light.Intensity, light.bUseTemperature, light.Temperature, -1);
		}
		Renderer2D::DrawSkyAtmosphere(skySunDirection);

		auto MeshView = registry.view<TransformComponent, MeshRendererComponent>();
		
		{
			if (Phaos::IsPhaosEnabled())
			{
				ODC_PROFILE_SCOPE("PhaosGI Rendering");
				Phaos::BeginFrame(camera.GetPosition());
				for (auto entity : MeshView)
				{
					auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
					Renderer2D::PrepareMesh(mesh, static_cast<int>(entity));
					Phaos::SubmitMesh(static_cast<uint32_t>(entity), transform.Transform(), mesh);
				}
				Phaos::FinalizeScene();
				Phaos::UpdateDirectLighting();
				Phaos::UpdateIndirectLighting(2);
				Phaos::EndFrame();

				Phaos::BindForRendering(.35f, true);
			}

			for (auto entity : MeshView)
			{
				auto [transform, mesh] = MeshView.get<TransformComponent, MeshRendererComponent>(entity);
				Renderer2D::DrawMesh(transform.Transform(), mesh, (int)entity);
			}

			Phaos::DrawDebug();
		}

		Renderer2D::EndRenderPass(Renderer2D::RenderPass::Geometry);

		// 3. Lighting pass (PBR forward pass in the current renderer)
		Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Lighting);

		Renderer2D::EndRenderPass(Renderer2D::RenderPass::Lighting);

		// 4. Transparent/effects pass
		Renderer2D::BeginRenderPass(Renderer2D::RenderPass::Transparent);
		Renderer2D::EndRenderPass(Renderer2D::RenderPass::Transparent);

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

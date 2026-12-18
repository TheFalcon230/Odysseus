#pragma once
#include "entt.hpp"
#include <Odysseus/Core/Timestep.h>
#include "Odysseus/Renderer/EditorCamera.h"
#include <Odysseus/Renderer/Texture.h>


namespace Odysseus
{
	class Object;
	class ODYSSEUS_API Scene
	{
	public:
		Scene();
		~Scene();

		Object CreateObject(std::string name = "");
		Object CreateSprite(std::string name = "");
		Object CreatePointLight(std::string name = "");
		Object CreateDirectionalLight(std::string name = "");
		Object CreateMesh(std::string filePath, std::string name = "");
		void DestroyObject(Object object);

		void UpdateEditor(Timestep time, EditorCamera& camera);
		void UpdateRuntime(Timestep time);
		void OnViewportResize(uint32_t newWidth, uint32_t newHeight);

		Object GetMainCamera();

	private:
		template<typename T>
		void OnComponentAdded(Object object, T& component);
		void RenderShadowPass(const glm::mat4& cameraProjection, const glm::mat4& cameraView, float cameraFarClip);
		void RenderPointShadowPass(float cameraFarClip);
	private:
		uint32_t viewportWidth = 0, viewportHeight = 0;

		Ref<Texture2D> m_Texture;

		Ref<Texture2D> defaultAlbedoTexture, defaultNormalTexture, defaultORMTexture;
		entt::registry registry;

		friend class Object;
		friend class HierarchyPanel;
		friend class SceneSerializer;
	};
}
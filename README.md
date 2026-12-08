# Odysseus

A cross-platform C++ graphics engine focused on efficient 2D/3D rendering with Vulkan and modern ECS architecture. Currently optimized for Windows x64, developed as a research project exploring high-performance rendering techniques and Unity Ragnarok integration.

## 🚀 Features

- **Modern Rendering API**: Batch-based vertex processing with customizable quad properties
- **Material System**: PBR (Physically Based Rendering) support with roughness, metallic, AO, and ORM maps
- **Entity Component System**: Built on entt library for efficient entity management
- **Scene Management**: Factory-based object creation for lights, spheres, cubes, and custom objects
- **UI Integration**: ImGui/ImPlot integration for content browser and debugging panels
- **Shader Pipeline**: Vulkan shaders compiled with ShaderC and SPIR-V cross-compilation
- **Camera System**: Multiple camera types (orthographic, perspective, editor)

## 🏗️ Architecture

### Layer-Based Design

The engine uses a layer stack architecture for modular component management:

```cpp
class Application {
    LayerStack m_LayerStack; // Manages different system layers
};

void Application::PushLayer(Layer* layer);
```

This enables clean separation of concerns between rendering, physics, input systems.

### Entity Component System (ECS)

Uses `entt.hpp` for efficient entity-component storage:

```cpp
class Scene {
    entt::registry registry; // ECS registry
};

Object Object::CreateSphere(std::string name = "");
Object Object::CreatePointLight(std::string name = "");
```

### Rendering Pipeline

Batch rendering with custom quad properties and material system:

```cpp
struct QuadProperties {
    glm::mat4 transform = glm::mat4(1.0f);
    Ref<Texture2D> texture;
    glm::vec4 baseColor = glm::vec4(1.0f);
    float tilingFactor = 1.0f;
};

struct MaterialProperties {
    float roughness = 0.5f;       // PBR: surface roughness (0.0-1.0)
    float metallic = 0.5f;        // PBR: metalness (0.0-1.0)
    float ao = 0.0f;              // Ambient occlusion
    float tilingFactor = 1.0f;    // Texture tiling
};
```

### Platform Support

**Windows x64 only** (x86 explicitly unsupported):

```cpp
#ifdef _WIN64
    #define ODC_PLATFORM_WINDOWS 
#else
    #error "x86 builds are not supported!"
#endif
```

## 🔧 Build System

### Dependencies (via Vulkan SDK)

| Category | Library | Purpose |
|----------|---------|---------|
| **Core** | GLFW | Window handling, input, OpenGL extensions |
| **Shader API** | GLAD | OpenGL function loader |
| **UI Frameworks** | ImGui/ImPlot | GUI framework and plotting |
| **Math** | glm | GPU math library |
| **Image Loading** | stb_image | Static bitmap loader |
| **ECS** | entt | Entity-component storage system |
| **Shader Tools** | ShaderC | Vulkan shader compilation (debug) |
| **Shader Tools** | SPIR-V Cross | GLSL to SPIR-V translation |

Additional vendor libraries: `yaml-cpp` (serialization), `ImGuizmo` (3D manipulation UI), `Vulkan SDK` (platform API).

### Build Configuration

The project uses **Premake5** with Visual Studio targets supporting three configurations:
- Debug
- Release
- Distribution (Dist)

All builds target **x64 Platform**:

```lua
-- Dependencies.lua
Library["Vulkan"] = "%{LibraryDir.VulkanSDK}/vulkan-1.lib"
Library["ShaderC_Debug"] = "%{LibraryDir.VulkanSDK}/shaderc_sharedd.lib"
Library["SPIRV_Cross_Debug"] = "%{LibraryDir.VulkanSDK}/spirv-cross-cored.lib"
```

## 📁 Project Structure

```
Odysseus/
├── Odysseus/                 # Core engine source files
│   ├── src/Odysus/Odysus/  # Main engine modules
│   │   ├── Core/           # Platform, logging, core utilities
│   │   ├── Renderer/       # Rendering system (2D/3D)
│   │   └── Scene/          # ECS and scene management
│   ├── src/Hazel/          # Hazel framework integration
│   ├── Odysseus.vcxproj    # Visual Studio project file
│   └── ...
├── OdysseusEngine/         # Main application (Unity Ragnarok integration)
│   ├── assets/shaders/     # Shaders source and compiled SPIR-V
│   ├── vendor/             # External libraries (GLFW, glm, etc.)
│   └── ...
└── Dependencies.lua        # Dependency configuration for build
```

## 🎨 Rendering Capabilities

### 2D Drawing

- `DrawQuad()` - Basic quad rendering with transform and color
- `DrawTexture()` - Quad with texture and PBR material support
- `DrawSprite()` - Sprite renderer with component integration

### 3D Primitives

- `DrawCube()` - Solid cube rendering
- `DrawSphere()` - Multiple variants:
  - Simple solid color sphere
  - Textured sphere with PBR materials (normal/ORM maps)
  - Component-based sphere (`SphereRendererComponent`)

### Lighting

- `DrawPointLight()` - Point light source
- `DrawDirectionalLight()` - Directional parallel light

## 🔍 Recent Development History

Recent commits show active development on:

1. **Sphere mesh implementation** (commit `12aaed7`)
2. **PBR shader 1.0** (commits `4113041`, `332a57f`)
3. **Vulkan implementation** and shader pipeline optimization
4. **Unity Ragnarok integration** - migration/adaptation work

## 🛠️ Development Notes

- Debug breakpoints supported (`ODC_DEBUGBREAK()`)
- Profiling integration: JSON export to profile files
- Assertions enabled via `ODC_ENABLE_ASSERTS` macro
- Cross-platform shader compilation with multiple debug/release variants
- Friend declarations for UI panels (HierarchyPanel, SceneSerializer)

---

🤖 Generated with [Claude Code](https://claude.com/claude-code)

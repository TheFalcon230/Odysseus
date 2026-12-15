project "Odysseus"
	kind "StaticLib"
	language "C++"
	cppdialect "C++17"
	staticruntime "off"

	targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
	objdir ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

	pchheader "odcpch.h"
	pchsource "src/odcpch.cpp"

	files
	{
		"src/**.h",
		"src/**.cpp",
		"vendor/stb_image/**.cpp",
		"vendor/stb_image/**.h",
		"vendor/glm/glm/**.hpp",
		"vendor/glm/glm/**.inl",
		"vendor/imguizmo/ImGuizmo.h",
		"vendor/imguizmo/ImGuizmo.cpp",
		"vendor/imgui/imgui.h",
		"vendor/imgui/imgui.cpp",

		"vendor/Icons/IconsFontAwesome6.h",

		"vendor/implot/implot.h",
		"vendor/implot/implot.cpp",
		"vendor/implot/implot_demo.cpp",
		"vendor/implot/implot_internal.h",
		"vendor/implot/implot_items.cpp"
	}

	defines
	{
		"_CRT_SECURE_NO_WARNINGS",
		"GLFW_INCLUDE_NONE",
		"_SECURE_SCL=0"
	}

	includedirs
	{
		"src",
		"vendor/spdlog/include",
		"%{IncludeDir.GLFW}",
		"%{IncludeDir.GLAD}",
		"%{IncludeDir.ImGui}",
		"%{IncludeDir.ImPlot}",
		"%{IncludeDir.glm}",
		"%{IncludeDir.stb_image}",
		"%{IncludeDir.entt}",
		"%{IncludeDir.yaml_cpp}",
		"%{IncludeDir.Assimp}",
		"%{IncludeDir.BuiltAssimp}",
		"%{IncludeDir.ImGuizmo}",
		"%{IncludeDir.Icons}",
		"%{IncludeDir.VulkanSDK}"
	}

	links
	{
		"GLFW",
		"Glad",
		"ImGui",
		"yaml-cpp",
		"opengl32.lib"
	}


	filter "files:vendor/ImPlot/**.cpp"
	enablepch "Off"

	filter "files:vendor/imgui/**.cpp"
	enablepch "Off"

	filter "files:vendor/imguizmo/**.cpp"
	enablepch "Off"

	filter "system:windows"
		systemversion "latest"
		
		links
		{
			"%{Library.WinSock}",
			"%{Library.WinMM}",
			"%{Library.WinVersion}",
			"%{Library.BCrypt}"
		}

		buildoptions { "/utf-8" }

	filter "configurations:Debug"
		defines "ODC_DEBUG"
		runtime "Debug"
		symbols "on"

		links
		{
			"%{Library.assimp_debug}",
			"%{Library.ShaderC_Debug}",
			"%{Library.SPIRV_Cross_Debug}",
			"%{Library.SPIRV_Cross_GLSL_Debug}"
		}

	filter "configurations:Release"
		defines "ODC_RELEASE"
		runtime "Release"
		optimize "on"

		links
		{
			"%{Library.assimp_release}",
			"%{Library.ShaderC_Release}",
			"%{Library.SPIRV_Cross_Release}",
			"%{Library.SPIRV_Cross_GLSL_Release}"
		}

	filter "configurations:Dist"
		defines "ODC_DIST"
		runtime "Release"
		optimize "on"

		links
		{
			"%{Library.assimp_release}",
			"%{Library.ShaderC_Release}",
			"%{Library.SPIRV_Cross_Release}",
			"%{Library.SPIRV_Cross_GLSL_Release}"
		}
project "OdysseusEngine"
		kind "ConsoleApp"
		language "C++"
		cppdialect "C++17"
		staticruntime "off"
	
		targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
		objdir ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")
	
		files
		{
			"src/**.h",
			"src/**.cpp"
		}
	
		includedirs
		{
			"%{wks.location}/Odysseus/vendor/spdlog/include",
			"%{wks.location}/Odysseus/src",
			"%{wks.location}/Odysseus/vendor",
			"%{IncludeDir.glm}",
			"%{IncludeDir.ImGui}",
			"%{IncludeDir.ImPlot}",
			"%{IncludeDir.entt}",
			"%{IncludeDir.ImGuizmo}",
			"%{IncludeDir.GLFW}",
			"%{IncludeDir.Icons}",
			"%{IncludeDir.Assimp}",
			"%{IncludeDir.BuiltAssimp}"
		}
	
		links
		{
			"Odysseus"
		}
	
		filter "system:windows"
			systemversion "latest"

			buildoptions { "/utf-8" }
	
		filter "configurations:Debug"
			defines "ODC_DEBUG"
			runtime "Debug"
			symbols "On"
			postbuildcommands { "{COPY} %{wks.location}/vendor/Assimp/build/x64/bin/Debug/assimp-vc143-mtd.dll %{cfg.targetdir}" }

		filter "configurations:Release"
			defines "ODC_RELEASE"
			runtime "Release"
			optimize "On"
			postbuildcommands { "{COPY} %{wks.location}/vendor/Assimp/build/x64/bin/Release/assimp-vc143-mt.dll %{cfg.targetdir}" }

		filter "configurations:Dist"
			defines "ODC_DIST"
			runtime "Release"
			optimize "On"
			postbuildcommands { "{COPY} %{wks.location}/vendor/Assimp/build/x64/bin/Release/assimp-vc143-mt.dll %{cfg.targetdir}" }
-- premake5.lua
workspace "FbxViewer"
    configurations { "Debug", "Release" }
    architecture "x86_64"

project "FbxViewer"
   kind "WindowedApp"
   language "C++"
   targetdir "bin/%{cfg.buildcfg}"

   files { "src/**.h", "src/**.cpp", "src/**.c" }
   includedirs { "src" }
   defines { "UFBX_REAL_IS_FLOAT" }

   filter "configurations:Debug"
      defines { "DEBUG" }
      symbols "On"

   filter "configurations:Release"
      defines { "NDEBUG" }
      optimize "On"

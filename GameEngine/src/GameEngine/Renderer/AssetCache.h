#pragma once

#include "GameEngine/Core/Core.h"
#include "Mesh.h"
#include "Texture.h"

#include <cstdint>
#include <string>

namespace GameEngine
{
	// Shares meshes and textures between objects. An asset stays loaded
	// as long as something uses it. Needs an OpenGL context, not thread safe.
	class GAMEENGINE_API AssetCache
	{
	public:
		// source is "cube", "sphere" or a path to an .obj file, returns nullptr when it can not be loaded
		static Ref<Mesh> GetMesh(const std::string& source);

		// A texture that can not be loaded is replaced by a single magenta pixel
		static Ref<Texture2D> GetTexture(const std::string& path);

		static uint32_t GetLoadedMeshCount();
		static uint32_t GetLoadedTextureCount();
	};
}

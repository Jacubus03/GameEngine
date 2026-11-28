#include "AssetCache.h"

#include "GameEngine/Core/Log.h"
#include "MeshData.h"

#include <filesystem>
#include <memory>
#include <unordered_map>

namespace GameEngine
{
	namespace
	{
		std::unordered_map<std::string, std::weak_ptr<Mesh>>& Meshes()
		{
			static std::unordered_map<std::string, std::weak_ptr<Mesh>> meshes;
			return meshes;
		}

		std::unordered_map<std::string, std::weak_ptr<Texture2D>>& Textures()
		{
			static std::unordered_map<std::string, std::weak_ptr<Texture2D>> textures;
			return textures;
		}

		// The same file can be written in different ways
		std::string Normalize(const std::string& path)
		{
			return std::filesystem::path(path).lexically_normal().generic_string();
		}

		template<typename T>
		uint32_t CountAlive(std::unordered_map<std::string, std::weak_ptr<T>>& assets)
		{
			uint32_t count = 0;

			for (auto it = assets.begin(); it != assets.end(); )
			{
				if (it->second.expired())
				{
					it = assets.erase(it);
				}
				else
				{
					count++;
					++it;
				}
			}

			return count;
		}
	}

	Ref<Mesh> AssetCache::GetMesh(const std::string& source)
	{
		const std::string key = (source == "cube" || source == "sphere") ? source : Normalize(source);

		auto it = Meshes().find(key);

		if (it != Meshes().end())
		{
			if (Ref<Mesh> mesh = it->second.lock())
				return mesh;
		}

		auto data = MeshFactory::CreateFromSource(source);

		if (!data)
		{
			GE_LOG_CORE_ERROR("Could not load mesh {0}", source);
			return nullptr;
		}

		Ref<Mesh> mesh = Mesh::Create(*data);
		Meshes()[key] = mesh;

		return mesh;
	}

	Ref<Texture2D> AssetCache::GetTexture(const std::string& path)
	{
		const std::string key = Normalize(path);

		auto it = Textures().find(key);

		if (it != Textures().end())
		{
			if (Ref<Texture2D> texture = it->second.lock())
				return texture;
		}

		Ref<Texture2D> texture = Texture2D::Create(path);
		Textures()[key] = texture;

		return texture;
	}

	uint32_t AssetCache::GetLoadedMeshCount()
	{
		return CountAlive(Meshes());
	}

	uint32_t AssetCache::GetLoadedTextureCount()
	{
		return CountAlive(Textures());
	}
}

#include "OpenGLTexture.h"
#include <filesystem>
#include <iostream>
namespace GameEngine
{
	OpenGLTexture2D::OpenGLTexture2D(const std::string& path)
		: m_Path(path)
	{
		int width, height, channels;
		stbi_set_flip_vertically_on_load(1);

		// Always 4 channels, so every image has a supported format and rows are aligned
		stbi_uc* data = stbi_load(path.c_str(), &width, &height, &channels, 4);

		// One magenta pixel when the image can not be loaded
		const stbi_uc fallback[4] = { 255, 0, 255, 255 };

		if (!data)
		{
			GE_LOG_CORE_ERROR("Failed to load image {0}", path);
			width = 1;
			height = 1;
		}

		m_Width = width;
		m_Height = height;

		glCreateTextures(GL_TEXTURE_2D, 1, &m_RendererID);
		glTextureStorage2D(m_RendererID, 1, GL_RGBA8, m_Width, m_Height);

		glTextureParameteri(m_RendererID, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTextureParameteri(m_RendererID, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

		glTextureSubImage2D(m_RendererID, 0, 0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, data ? data : fallback);

		if (data)
			stbi_image_free(data);
	}

	OpenGLTexture2D::~OpenGLTexture2D()
	{
		glDeleteTextures(1, &m_RendererID);
	}

	void OpenGLTexture2D::Bind(uint32_t slot) const
	{
		glBindTextureUnit(slot, m_RendererID);
	}
}
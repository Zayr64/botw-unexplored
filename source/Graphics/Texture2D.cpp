#include "Texture2D.h"

#include <glad/glad.h>
#include <stb/stb_image.h>

#include "../Dds.h"
#include "../Log.h"
#include "../ImageOverride.h"
#include "CompressedTexture.h"
#include <unistd.h>
#include <map>
#include <vector>

namespace
{
	size_t s_LiveBytes = 0;

	// The images read from files, by path, while a Texture2D uses them. Their video memory is in s_LiveBytes once.
	struct Shared
	{
		unsigned int texture = 0;
		int width = 0;
		int height = 0;
		int channels = 0;
		size_t bytes = 0;
		int users = 0;
	};
	std::map<std::string, Shared> s_Shared;
}

Texture2D::Texture2D()
{

}

void Texture2D::Count(size_t bytes)
{
	s_LiveBytes = s_LiveBytes - m_Bytes + bytes;
	m_Bytes = bytes;
}

size_t Texture2D::LiveBytes()
{
	return s_LiveBytes;
}

Texture2D::Texture2D(const std::string& filepath)
{
	Load(filepath);
}

void Texture2D::Share(const std::string& filepath)
{
	Shared& shared = s_Shared[filepath];
	shared.texture = m_Texture;
	shared.width = m_Width;
	shared.height = m_Height;
	shared.channels = m_NrChannels;
	shared.bytes = m_Bytes;
	shared.users = 1;
	m_Bytes = 0; // counted with the shared image, until the last user is gone
	m_SharedPath = filepath;
}

void Texture2D::Release()
{
	if (!m_SharedPath.empty())
	{
		const auto shared = s_Shared.find(m_SharedPath);
		if (shared != s_Shared.end() && --shared->second.users == 0)
		{
			glDeleteTextures(1, &shared->second.texture);
			s_LiveBytes -= shared->second.bytes;
			s_Shared.erase(shared);
		}
		m_SharedPath.clear();
		m_Texture = 0;
		return;
	}
	Count(0);
	if (m_Texture != 0)
	{
		glDeleteTextures(1, &m_Texture);
		m_Texture = 0;
	}
}

void Texture2D::Load(const std::string& filepath)
{
	Release();
	const auto shared = s_Shared.find(filepath);
	if (shared != s_Shared.end())
	{
		shared->second.users++;
		m_Texture = shared->second.texture;
		m_Width = shared->second.width;
		m_Height = shared->second.height;
		m_NrChannels = shared->second.channels;
		m_SharedPath = filepath;
		return;
	}

	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &m_Texture);
	glBindTexture(GL_TEXTURE_2D, m_Texture);

	// Set the texture wrapping/filtering options on the currently bound texture object.
	// Mipmaps keep images clean when they are drawn smaller than their size (icons, the map zoomed out).
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	stbi_set_flip_vertically_on_load(true);

	// A BC1 copy next to the image (romfs:/map-lowres.dds, made by tools/map_dds.cpp) takes an eighth of the video
	// memory, where the GPU reads BC1: the map drawn under everything stays loaded the whole time.
	const std::string ddsPath = Dds::SiblingPath(filepath);
	if (!ddsPath.empty() && access(ddsPath.c_str(), R_OK) == 0 && CompressedTexture::Bc1Supported())
	{
		std::vector<uint8_t> file;
		Dds::Info info;
		if (CompressedTexture::ReadFile(ddsPath, file) && Dds::Parse(file.data(), file.size(), info))
		{
			const unsigned int error = CompressedTexture::Upload(file.data(), info);
			if (error == 0)
			{
				m_Width = info.width;
				m_Height = info.height;
				m_NrChannels = 3;
				size_t bytes = 0;
				for (int i = 0; i < info.levelCount; i++)
					bytes += info.levels[i].size;
				Count(bytes);
				Log("Texture BC1", ddsPath);
				Share(filepath);
				return;
			}
			Log("Could not load the BC1 texture (GL error " + std::to_string(error) + "), using the image", ddsPath);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
		}
		else
			Log("Not a BC1 DDS, using the image", ddsPath);
	}

	// A sharper copy on the SD card replaces the image, drawn at the size of the original.
	int logicalWidth = 0, logicalHeight = 0, logicalChannels = 0;
	unsigned char* data = nullptr;
	const std::string overridePath = ImageOverride::Candidate(filepath);
	if (!overridePath.empty() && access(overridePath.c_str(), R_OK) == 0 &&
		stbi_info(filepath.c_str(), &logicalWidth, &logicalHeight, &logicalChannels))
	{
		data = stbi_load(overridePath.c_str(), &m_Width, &m_Height, &m_NrChannels, 0);
		if (data)
			Log("Texture from SD", overridePath);
		else
			Log("Could not load texture from SD, using the built-in one", overridePath);
	}
	const bool overridden = data != nullptr;
	if (!data)
		data = stbi_load(filepath.c_str(), &m_Width, &m_Height, &m_NrChannels, 0);

	if (data)
	{
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows of RGB images are not always a multiple of 4 bytes
		if (m_NrChannels == 3)
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, m_Width, m_Height, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
		if (m_NrChannels == 4)
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		// Four bytes a pixel on the GPU, a third more for the mipmaps
		Count(static_cast<size_t>(m_Width) * m_Height * 4 * 4 / 3);
		if (overridden)
		{
			m_Width = logicalWidth;
			m_Height = logicalHeight;
		}
		Share(filepath);
	}
	else
	{
		if (filepath != "")
			Log("Failed to load texture", filepath);
		else
			Log("Failed to load texture (empty path)");
	}

	stbi_image_free(data);
}

void Texture2D::Bind()
{
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_Texture);
}

void Texture2D::Unbind()
{
	glBindTexture(GL_TEXTURE_2D, 0);
}

Texture2D::~Texture2D()
{
    Release();
}

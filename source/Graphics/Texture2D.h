#pragma once

#include <glad/glad.h>

#include <string>

class Texture2D
{
public:
	Texture2D();
	Texture2D(const std::string& filepath);
	Texture2D(const Texture2D&) = delete;
	Texture2D& operator=(const Texture2D&) = delete;

	// An image read from a file is shared by path (0.2.12): another Texture2D of the same file takes the same texture,
	// decoded and sent to the GPU once, and the last one deleted deletes it. Until then the legend, the map's icons, the
	// Korok card and every card opened each decoded their own copy.
	void Load(const std::string& filepath);

	void Bind();
	void Unbind();

	// The video memory this image takes (0 until it is known), added to what all the images alive take.
	void Count(size_t bytes);
	static size_t LiveBytes();

	~Texture2D();

public:
	unsigned int m_Texture = 0;

	int m_Width = 0;
	int m_Height = 0;
	int m_NrChannels = 0;
	size_t m_Bytes = 0;

private:
	void Share(const std::string& filepath);
	void Release();

	std::string m_SharedPath; // the file of a shared image; empty for an image of its own
};


// SLC Engine - image loading (PNG, JPG, BMP, TGA, GIF, PSD via stb_image)
#pragma once
#include <string>
#include <vector>

// Loads an image as 8-bit RGBA, bottom row first (as OpenGL expects). Path is UTF-8.
bool loadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& w, int& h);
bool isImageFile(const std::string& path);

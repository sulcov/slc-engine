#include "image.h"
#include <cctype>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_WINDOWS_UTF8
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_FAILURE_USERMSG
#include "../third_party/stb/stb_image.h"

bool loadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& w, int& h) {
    int comp = 0;
    stbi_set_flip_vertically_on_load(1);
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!data) return false;
    pixels.assign(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    return true;
}

bool isImageFile(const std::string& path) {
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string e = path.substr(dot + 1);
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e == "png" || e == "jpg" || e == "jpeg" || e == "bmp" || e == "tga" || e == "gif" || e == "psd";
}

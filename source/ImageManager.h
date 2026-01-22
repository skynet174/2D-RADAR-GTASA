#pragma once

#include <d3d9.h>
#include <string>
#include <map>
#include <extensions/Paths.h>

class ImageManager
{
private:
    IDirect3DDevice9* m_device;
    std::map<std::string, IDirect3DTexture9*> m_textures;

public:
    ImageManager(IDirect3DDevice9* device);
    ~ImageManager();

    IDirect3DTexture9* Load(const std::string& path);
    void Unload(const std::string& path);
    void UnloadAll();
};

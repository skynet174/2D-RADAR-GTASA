#include "ImageManager.h"
#include <d3dx9.h>

ImageManager::ImageManager(IDirect3DDevice9* device)
    : m_device(device)
{
}

ImageManager::~ImageManager()
{
    UnloadAll();
}

IDirect3DTexture9* ImageManager::Load(const std::string& path)
{
    if (m_textures.find(path) != m_textures.end())
    {
        return m_textures[path];
    }

    IDirect3DTexture9* texture = nullptr;
    const char* fullPath = PLUGIN_PATH(path.c_str());
    if (SUCCEEDED(D3DXCreateTextureFromFileA(m_device, fullPath, &texture)))
    {
        m_textures[path] = texture;
    }

    return texture;
}

void ImageManager::Unload(const std::string& path)
{
    auto it = m_textures.find(path);
    if (it != m_textures.end())
    {
        if (it->second)
        {
            it->second->Release();
        }
        m_textures.erase(it);
    }
}

void ImageManager::UnloadAll()
{
    for (auto& pair : m_textures)
    {
        if (pair.second)
        {
            pair.second->Release();
        }
    }
    m_textures.clear();
}

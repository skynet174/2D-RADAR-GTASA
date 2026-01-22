#include <plugin.h>
#include "Renderer.h"
#include <Patch.h>

using namespace plugin;

struct Main
{
    static Renderer* s_pRadarRenderer;

    Main()
    {
        s_pRadarRenderer = new Renderer();

        // Инициализация после загрузки игры
        Events::initGameEvent += [] {
            // Инициализация картинок (в одну строчку)
            s_pRadarRenderer->InitImages();

            // Инициализация шейдера (в одну строчку)
            s_pRadarRenderer->InitShader(Shader::GetCircleShaderCode(), "Circle");
            
            // Инициализация шейдера обводки (в одну строчку)
            s_pRadarRenderer->InitBorderShader();

            // Заменяем функцию рендеринга
            #ifdef _DEBUG
            Events::drawRadarEvent += DrawRadar;
            #else
            patch::ReplaceFunction(0x58A330, DrawRadar);
            #endif
            };
    }

    ~Main()
    {
        delete s_pRadarRenderer;
        s_pRadarRenderer = nullptr;
    }

    static void DrawRadar()
    {
        if (!s_pRadarRenderer)
            return;

        IDirect3DDevice9* device = reinterpret_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (!device)
            return;

        s_pRadarRenderer->Draw();
    }
} gInstance;

Renderer* Main::s_pRadarRenderer = nullptr;

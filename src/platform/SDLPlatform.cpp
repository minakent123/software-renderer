#include "platform/SDLPlatform.h"

#include <SDL3/SDL.h>
#include <string>

namespace platform {
namespace {

KeyCode MapKeyCode(SDL_Keycode sdlKeyCode)
{
    switch (sdlKeyCode) {
    case SDLK_ESCAPE:
        return KeyCode::Escape;
    default:
        return KeyCode::Unknown;
    }
}

std::string BuildSdlError(const std::string& message)
{
    return message + ": " + SDL_GetError();
}

}  // namespace

struct SDLPlatform::Impl
{
    SDL_Window* pWindow = nullptr;
    SDL_Renderer* pRenderer = nullptr;
    SDL_Texture* pTexture = nullptr;
    InputState input;
    int width = 0;
    int height = 0;
    bool isValid = false;
    std::string lastError;
};

SDLPlatform::SDLPlatform(int width, int height, std::string_view title)
    : m_pImpl(std::make_unique<Impl>())
{
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        m_pImpl->lastError = BuildSdlError("SDL_Init failed");
        return;
    }

    m_pImpl->pWindow = SDL_CreateWindow(std::string(title).c_str(), width, height, SDL_WINDOW_RESIZABLE);
    if (m_pImpl->pWindow == nullptr) {
        m_pImpl->lastError = BuildSdlError("SDL_CreateWindow failed");
        SDL_Quit();
        return;
    }

    m_pImpl->pRenderer = SDL_CreateRenderer(m_pImpl->pWindow, nullptr);
    if (m_pImpl->pRenderer == nullptr) {
        m_pImpl->lastError = BuildSdlError("SDL_CreateRenderer failed");
        SDL_DestroyWindow(m_pImpl->pWindow);
        m_pImpl->pWindow = nullptr;
        SDL_Quit();
        return;
    }

    // Like SDL_RENDERER_PRESENTVSYNC in SDL2, vsync is a request: run without it if the driver refuses.
    static_cast<void>(SDL_SetRenderVSync(m_pImpl->pRenderer, 1));

    m_pImpl->width = width;
    m_pImpl->height = height;
    m_pImpl->isValid = true;
}

SDLPlatform::~SDLPlatform()
{
    if (m_pImpl == nullptr) {
        return;
    }

    if (m_pImpl->pTexture != nullptr) {
        SDL_DestroyTexture(m_pImpl->pTexture);
    }

    if (m_pImpl->pRenderer != nullptr) {
        SDL_DestroyRenderer(m_pImpl->pRenderer);
    }

    if (m_pImpl->pWindow != nullptr) {
        SDL_DestroyWindow(m_pImpl->pWindow);
    }

    SDL_Quit();
}

bool SDLPlatform::IsValid() const
{
    return m_pImpl->isValid;
}

std::string_view SDLPlatform::GetLastError() const
{
    return m_pImpl->lastError;
}

void SDLPlatform::BeginFrame()
{
    if (!m_pImpl->isValid) {
        return;
    }

    m_pImpl->input.BeginFrame();
}

void SDLPlatform::PollEvents()
{
    if (!m_pImpl->isValid) {
        return;
    }

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_QUIT:
            m_pImpl->input.quit = true;
            break;

        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const KeyCode code = MapKeyCode(event.key.key);
            m_pImpl->input.SetKeyDown(code, event.type == SDL_EVENT_KEY_DOWN);
            break;
        }

        case SDL_EVENT_MOUSE_MOTION:
            m_pImpl->input.mouseX = static_cast<int>(event.motion.x);
            m_pImpl->input.mouseY = static_cast<int>(event.motion.y);
            m_pImpl->input.mouseDeltaX += static_cast<int>(event.motion.xrel);
            m_pImpl->input.mouseDeltaY += static_cast<int>(event.motion.yrel);
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT) {
                m_pImpl->input.mouseDownL = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            }

            if (event.button.button == SDL_BUTTON_RIGHT) {
                m_pImpl->input.mouseDownR = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            }
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            m_pImpl->input.wheelDeltaY += event.wheel.y;
            break;

        case SDL_EVENT_WINDOW_RESIZED:
            m_pImpl->width = event.window.data1;
            m_pImpl->height = event.window.data2;
            break;

        default:
            break;
        }
    }
}

const InputState& SDLPlatform::GetInput() const
{
    return m_pImpl->input;
}

void SDLPlatform::PresentRgba8(const uint32_t* pPixels, int width, int height, int pitchBytes)
{
    if (!m_pImpl->isValid || pPixels == nullptr || width <= 0 || height <= 0) {
        return;
    }

    if (m_pImpl->pTexture == nullptr || m_pImpl->pTexture->w != width || m_pImpl->pTexture->h != height) {
        if (m_pImpl->pTexture != nullptr) {
            SDL_DestroyTexture(m_pImpl->pTexture);
            m_pImpl->pTexture = nullptr;
        }

        m_pImpl->pTexture = SDL_CreateTexture(
            m_pImpl->pRenderer,
            SDL_PIXELFORMAT_RGBA32,
            SDL_TEXTUREACCESS_STREAMING,
            width,
            height);
        if (m_pImpl->pTexture == nullptr) {
            m_pImpl->lastError = BuildSdlError("SDL_CreateTexture failed");
            m_pImpl->input.quit = true;
            return;
        }

        // SDL3 scales textures with linear filtering by default; keep pixels sharp so rasterization stays visible.
        if (!SDL_SetTextureScaleMode(m_pImpl->pTexture, SDL_SCALEMODE_NEAREST)) {
            m_pImpl->lastError = BuildSdlError("SDL_SetTextureScaleMode failed");
            m_pImpl->input.quit = true;
            return;
        }
    }

    if (!SDL_UpdateTexture(m_pImpl->pTexture, nullptr, pPixels, pitchBytes)) {
        m_pImpl->lastError = BuildSdlError("SDL_UpdateTexture failed");
        m_pImpl->input.quit = true;
        return;
    }

    if (!SDL_RenderClear(m_pImpl->pRenderer)) {
        m_pImpl->lastError = BuildSdlError("SDL_RenderClear failed");
        m_pImpl->input.quit = true;
        return;
    }

    if (!SDL_RenderTexture(m_pImpl->pRenderer, m_pImpl->pTexture, nullptr, nullptr)) {
        m_pImpl->lastError = BuildSdlError("SDL_RenderTexture failed");
        m_pImpl->input.quit = true;
        return;
    }

    SDL_RenderPresent(m_pImpl->pRenderer);
}

double SDLPlatform::GetNowSeconds() const
{
    if (!m_pImpl->isValid) {
        return 0.0;
    }

    return static_cast<double>(SDL_GetPerformanceCounter()) / static_cast<double>(SDL_GetPerformanceFrequency());
}

int SDLPlatform::GetWidth() const
{
    return m_pImpl->width;
}

int SDLPlatform::GetHeight() const
{
    return m_pImpl->height;
}

}  // namespace platform

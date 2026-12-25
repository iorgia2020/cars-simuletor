#include "app/Window.h"
#include "core/Log.h"
#include <algorithm>

namespace gcs {

void Window::open(int width, int height, bool fullscreen, bool hidden) {
    if (width <= 0 || height <= 0) { // first start: most of the screen
        width = 1600;
        height = 900;
        if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) {
            width = std::min(int(float(m->w) * m->pixel_density * 0.8f), 2560);
            height = width * 9 / 16;
        }
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) flags |= SDL_WINDOW_HIDDEN;
    m_window = SDL_CreateWindow("Greece Car Simulator", width, height, flags);
    if (!m_window) fatal(std::string("Δεν άνοιξε παράθυρο.\nThe window could not be opened.\n\n") + SDL_GetError());
    SDL_SetWindowMinimumSize(m_window, 160, 90);
    if (fullscreen) setFullscreen(true);
}

void Window::close() {
    if (m_window) SDL_DestroyWindow(m_window);
    m_window = nullptr;
}

void Window::setFullscreen(bool on) {
    m_fullscreen = on;
    SDL_SetWindowFullscreen(m_window, on);
    SDL_SyncWindow(m_window);
}

HWND Window::handle() const {
    return static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(m_window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

void Window::size(int& width, int& height) const { SDL_GetWindowSizeInPixels(m_window, &width, &height); }

} // namespace gcs

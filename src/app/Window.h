// The window of the game (SDL3)
#pragma once
#include <windows.h>
#include <SDL3/SDL.h>

namespace gcs {

class Window {
public:
    void open(int width, int height, bool fullscreen, bool hidden);
    void close();
    void show() { SDL_ShowWindow(m_window); }
    void setFullscreen(bool on); // borderless, at the resolution of the desktop
    bool isFullscreen() const { return m_fullscreen; }
    SDL_Window* sdl() const { return m_window; }
    HWND handle() const;
    void size(int& width, int& height) const; // in pixels

private:
    SDL_Window* m_window = nullptr;
    bool m_fullscreen = false;
};

} // namespace gcs

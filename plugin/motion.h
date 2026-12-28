// Short animations: how menus, windows, panels and controls come and go.
#pragma once
#include "paint.h"
#include <memory>

namespace reforged {

class Glass;

enum class Motion { Menus, Windows, Panels, Controls };

/// Milliseconds; 0 if switched off here or in Windows.
int Duration(Motion kind);
/// False if Windows itself is set to show no animations.
bool WindowsAnimates();
/// Progress from 0 to 1 along the chosen curve. "Spring" goes a little too far and comes back.
double Curve(double time);

/// A value on its way to another one.
class Tween {
public:
    explicit Tween(Motion kind = Motion::Controls) : m_kind(kind) {}
    void Jump(double value) { m_from = m_to = value; m_known = true; }
    void Go(double value);           ///< The first value is taken at once.
    void Play(double from, double to);
    double Value() const;
    bool Moving() const;
private:
    Motion m_kind;
    double m_from = 0, m_to = 0;
    ULONGLONG m_start = 0;
    bool m_known = false;
};

/// Lets a window that is about to be shown, or has just been, fade in.
void Appear(HWND window);
/// Leaves a fading picture of a window that is about to be hidden.
void Vanish(HWND window, Motion kind);
/// Plays the opening of a menu inside its own window.
void Unfold(HWND menu, const Glass& glass);

/// Keeps the old picture of an area in view during a change, then lets the new one shine through.
class Dissolve {
public:
    Dissolve(HWND window, Motion kind);
    ~Dissolve();
    Dissolve(const Dissolve&) = delete;
    Dissolve& operator=(const Dissolve&) = delete;
private:
    struct Shared;
    std::shared_ptr<Shared> m_shared;
    friend void Vanish(HWND, Motion);
};

} // namespace reforged

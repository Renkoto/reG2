// On-screen controls for touch screens (Android): the web page's layout (web/site/touch.js) drawn by the renderer.
// They drive a virtual gamepad, so the port's pad support does the rest (compat/src/pad.cpp):
// - on foot, a floating stick on the left half walks where it points on the screen; on the right, ATTACK, JUMP, ENTER
//   and the weapons; with TWIN STICK, the right half is a second floating stick that aims and fires while pushed far
//   enough;
// - in a vehicle, the left stick steers; GAS and BRAKE (RT, LT), FIRE, HORN and EXIT on the right;
// - in the menus, taps reach the game as the mouse; a d-pad, OK (A) and BACK (B); a tap skips the intro;
// - in a network game's round, SCORES (Back) and CHAT (F10); its results take the menus' d-pad and OK;
// - typing text brings up the system's on-screen keyboard.
#pragma once

union SDL_Event;

namespace PortTouch
{
// Every SDL event as the message loop pumps them: true if the controls took it (a finger on them).
bool Event(const SDL_Event& e);
// After the events: held buttons' minimum press, the d-pad's steps and repeats, the virtual pad's state.
void Update();
// Over the frame, as its scene ends.
void Draw();
// The controls are on the screen.
bool Shown();
// The left edge of the menus' OK and BACK while shown, in frame pixels; else the frame's width.
float MenuButtonsLeft();
// The top of the left stick at rest, in frame pixels.
float LeftStickTop();
} // namespace PortTouch

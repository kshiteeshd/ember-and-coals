#pragma once
// The game's mouse cursor: a smooth cartoon glove pointing up; while a button is held its
// finger bends down, pressing. Replaces the system arrow (hidden while over the window).
namespace ew::cursor {
void draw();
void exportPreview(const char* path);
}

#pragma once

#include <array>
#include <string>

#include "GUI/UI/UIBooks.h"

std::string GetMapBookHintText(int mouse_x, int mouse_y);  // sub_444564

struct GUIWindow_MapBook : public GUIWindow_Book {
    GUIWindow_MapBook();
    virtual ~GUIWindow_MapBook() {}

    virtual void Update() override;

 private:
    GraphicsImage *_mm8Header = nullptr;
    std::array<GUIButton *, 6> _mm8Buttons = {};
};

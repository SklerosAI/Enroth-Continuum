#pragma once

#include <cstdint>
#include <memory>

#include "GUI/GUIWindow.h"

class GUIFont;

class GUICredits : public GUIWindow {
 public:
    GUICredits();
    virtual ~GUICredits();

    virtual void Update() override;

 private:
    std::unique_ptr<GUIFont> _fontQuick;
    std::unique_ptr<GUIFont> _fontCChar;

    GraphicsImage *_mm6TitleTexture = nullptr;
    std::unique_ptr<GraphicsImage> _creditsTexture;
    int64_t _scrollStartedAt = 0;
    float _moveY = 0;
};

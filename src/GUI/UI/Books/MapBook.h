#pragma once

#include <array>
#include <string>
#include <optional>
#include <vector>

#include "Engine/MM8/MM8MapNotes.h"

#include "GUI/UI/UIBooks.h"
#include "GUI/UI/Books/WorldMap.h"

std::string GetMapBookHintText(int mouse_x, int mouse_y);  // sub_444564

struct GUIWindow_MapBook : public GUIWindow_Book {
    GUIWindow_MapBook();
    virtual ~GUIWindow_MapBook();

    virtual void Update() override;

    void beginMM8Note();
    void controlMM8Note(int action);
    bool cancelMM8Note();
    bool acceptsMM8NoteInput() const;
    std::string mm8NoteHint(Pointi point) const;

    bool showsWorldMap() const {
        return _worldMap;
    }

 private:
    void drawMM8Notes();
    void showMM8NoteControls(bool visible);
    void showWorldMap(bool show);
    void drawWorldMap();

    bool _mm8EditingNote = false;
    std::optional<size_t> _mm8NoteIndex;
    mm8::MapNotePoint _mm8NotePosition;
    int _mm8NoteMap = -1;
    std::vector<uint8_t> _mm8NoteSnapshot;
    std::array<GUIButton *, 3> _mm8NoteControls = {};
    GraphicsImage *_mm8Header = nullptr;
    std::array<GUIButton *, 6> _mm8Buttons = {};
    bool _worldMap = false;
    std::optional<WorldMapMarker> _worldMapMarker;
    GUIButton *_worldMapButton = nullptr;
};

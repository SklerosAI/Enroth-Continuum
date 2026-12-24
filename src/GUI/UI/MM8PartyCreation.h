#pragma once

#include <array>
#include <memory>
#include <optional>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Engine/MM8/MM8ClassFormIdentity.h"
#include "Engine/MM8/MM8AppearanceIdentity.h"
#include "Engine/MM8/MM8PcNames.h"

#include "Engine/Objects/CharacterEnums.h"

#include "GUI/GUIWindow.h"

#include "Library/Random/MersenneTwisterRandomEngine.h"

struct Party;
class GUIFont;
class GraphicsImage;
class Character;

/** MM8 creates one protagonist; the other occupied slots are filled through recruitment. */
class GUIWindow_MM8PartyCreation : public GUIWindow {
 public:
    GUIWindow_MM8PartyCreation();
    ~GUIWindow_MM8PartyCreation() override;
    void Update() override;
    void processMessages();
    void showHint(Pointi position);
    bool completeCreation();
    bool acceptsNameInput() const;

 private:
    bool resourcesCurrent() const;
    mm8::ClassFormIdentity selectedClass(int face) const;
    void changeClass(int direction);
    void changeFace(int direction);
    void chooseAppearanceAndClass(size_t appearanceIndex, int classIndex);
    void changeVoice(int direction);
    void loadPortrait(const Character &hero);
    void resetChoices();
    void suggestName(Character &hero);
    Skill availableSkill(int row) const;

    std::unique_ptr<GUIFont> _font;
    std::array<Recti, 7> _statValueBounds;
    GraphicsImage *_background = nullptr;
    std::unique_ptr<GraphicsImage> _portrait;
    struct BodyLayer {
        Recti rectangle;
        std::unique_ptr<GraphicsImage> image;
    };
    std::vector<BodyLayer> _bodyLayers;
    std::unique_ptr<GraphicsImage> _bodyBackground;
    int _loadedFace = -1;
    int _defaultVoice = 0;
    std::optional<mm8::AppearanceSelection> _loadedSelection;
    Attribute _selectedStat = ATTRIBUTE_MIGHT;
    bool _showIncomplete = false;
    bool _showIncompatible = false;
    uint64_t _resources = 0;
    uint64_t _session = 0;
    const Party *_party = nullptr;
    std::vector<mm8::ClassFormIdentity> _classes;
    int _classIndex = -1; // Native appearance-linked choice, followed by explicit registered choices.
    int _skillPage = 0;
    std::vector<mm8::AppearanceIdentity> _appearances;
    size_t _appearanceIndex = 0;
    mm8::PcNameDeck _pcNames;
    MersenneTwisterRandomEngine _nameRandom;
    bool _nameTyped = false;
};

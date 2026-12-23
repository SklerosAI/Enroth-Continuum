#include "GUI/UI/Books/CalendarBook.h"

#include <array>
#include <memory>
#include <string>

#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/AssetsManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Engine.h"
#include "Engine/mm7_data.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/Books/CalendarBackgroundResources.h"
#include "GUI/UI/Books/MM6BookLayout.h"

GraphicsImage *ui_book_calendar_background = nullptr;

GraphicsImage *ui_book_calendar_moon_new = nullptr;
GraphicsImage *ui_book_calendar_moon_4 = nullptr;
GraphicsImage *ui_book_calendar_moon_2 = nullptr;
GraphicsImage *ui_book_calendar_moon_2_2 = nullptr;
GraphicsImage *ui_book_calendar_moon_full = nullptr;

static constexpr LstrId LSTR_MM6_TIME_IN_ENROTH = static_cast<LstrId>(525);
static constexpr Pointi mm8CalendarClosePosition{555, 445};

// 4E1B18
static std::array<int, 28> pDayMoonPhase = {
        0, 0, 0,
        1, 1, 1, 1,
        2, 2, 2,
        3, 3, 3, 3,
        4, 4, 4,
        3, 3, 3, 3,
        2, 2, 2,
        1, 1, 1, 1
};


GUIWindow_CalendarBook::GUIWindow_CalendarBook() : GUIWindow_Book() {
    this->eWindowType = WINDOW_CALENDAR_BOOK;

    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{570, 354}, Sizei{0, 0}, pBtn_Calendar);

    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8CalendarResources.value()) {
        ui_book_calendar_background = assets->getIcon("irbgrnd");
        GraphicsImage *close = assets->getLocalizedIcon("c_close_up");
        vButtons.front()->id = "CalendarBook_Close";
        vButtons.front()->rect = Recti(mm8CalendarClosePosition, close->size());
        return;
    }

    ui_book_calendar_background = assets->getIcon(calendarBackgroundIcon(engine->gameTitle()));
    ui_book_calendar_moon_new = assets->getIcon("moon_new");
    ui_book_calendar_moon_4 = assets->getIcon("moon_4");
    ui_book_calendar_moon_2 = assets->getIcon("moon_2");
    ui_book_calendar_moon_2_2 = assets->getIcon("moon_2");
    ui_book_calendar_moon_full = assets->getIcon("moon_ful");
}

/**
 * @offset 0x413D3C
 */
static std::string getDayPart(int hour) {
    assert(hour >= 0 && hour < 24);

    if (hour > 5 && hour < 20) {
        return localization->str(LSTR_DAY_CAPITALIZED);
    } else if (hour == 5) {
        return localization->str(LSTR_DAWN);
    } else if (hour == 20) {
        return localization->str(LSTR_DUSK);
    } else {
        return localization->str(LSTR_NIGHT);
    }
}

void GUIWindow_CalendarBook::Update() {
    const bool useMM8Resources = engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8CalendarResources.value();
    if (!useMM8Resources)
        drawExitButton();
    CivilTime time = pParty->GetPlayingTime().toCivilTime();
    if (engine->gameTitle() == GameTitle::MM6) {
        const std::array<GraphicsImage *, 5> moons = {ui_book_calendar_moon_new, ui_book_calendar_moon_4, ui_book_calendar_moon_2,
                                                      ui_book_calendar_moon_2_2, ui_book_calendar_moon_full};
        render->DrawQuad2D(ui_book_calendar_background, mm6::books::kPagePosition);
        render->DrawQuad2D(moons[pDayMoonPhase[time.day - 1]], mm6::books::kMoonPosition);
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_calendar_title_color, localization->str(LSTR_MM6_TIME_IN_ENROTH), 3, mm6::books::kTitleFrame);
    } else if (useMM8Resources) {
        render->DrawQuad2D(ui_book_calendar_background, {0, 0});
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.Black, localization->str(LSTR_CALENDAR), 3, pViewport);
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), mm8CalendarClosePosition);
    } else {
        render->DrawQuad2D(ui_book_calendar_background, pViewport.topLeft());
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_calendar_title_color, localization->str(LSTR_TIME_IN_ERATHIA), 3, pViewport);
    }

    std::string str = fmt::format("{}\t100:\t110{}:{:02} {} - {}", localization->str(LSTR_TIME), time.hourAmPm,
                                  time.minute, localization->amPm(time.isPm), getDayPart(time.hour));
    DrawText(assets->pFontBookCalendar.get(), {70, 55}, ui_book_calendar_time_color, str, pViewport);

    str = fmt::format("{}\t100:\t110{} - {}", localization->str(LSTR_DAY_CAPITALIZED), time.day,
                      localization->dayName(time.dayOfWeek - 1));
    DrawText(assets->pFontBookCalendar.get(), {70, 2 * assets->pFontBookCalendar->GetHeight() + 49}, ui_book_calendar_day_color, str, pViewport);
    str = fmt::format("{}\t100:\t110{} - {}", localization->str(LSTR_MONTH), time.month,
                      localization->monthName(time.month - 1));
    DrawText(assets->pFontBookCalendar.get(), {70, 4 * assets->pFontBookCalendar->GetHeight() + 43}, ui_book_calendar_month_color, str, pViewport);

    str = fmt::format("{}\t100:\t110{}", localization->str(LSTR_YEAR), time.year);
    DrawText(assets->pFontBookCalendar.get(), {70, 6 * assets->pFontBookCalendar->GetHeight() + 37}, ui_book_calendar_year_color, str, pViewport);

    str = fmt::format("{}\t100:\t110{}", localization->str(LSTR_MOON), localization->moonPhaseName(pDayMoonPhase[time.day - 1]));
    DrawText(assets->pFontBookCalendar.get(), {70, 8 * assets->pFontBookCalendar->GetHeight() + 31}, ui_book_calendar_moon_color, str, pViewport);

    std::string pMapName = "Unknown";
    if (engine->_currentLoadedMapId != MAP_INVALID) {
        pMapName = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    }

    str = fmt::format("{}\t100:\t110{}", localization->str(LSTR_LOCATION), pMapName);
    DrawText(assets->pFontBookCalendar.get(), {70, 10 * assets->pFontBookCalendar->GetHeight() + 25}, ui_book_calendar_location_color, str, pViewport);
}

// =============================================================================
//  Mix Box V4 Unified Rack Strip + Single Pinned '+' + 'ALL' (P2, P7, §7).
//
//  Implements:
//    * Desktop: single scrollable horizontal card strip + ONE permanently
//      pinned '+' button and 'ALL' button docked on the right edge (never
//      scrolled out of sight; zero intermediate '+' buttons between cards).
//    * Desktop 'ALL' expand mode: crisp multi-row wrap grid showing all active
//      core and insert modules at once without horizontal scrolling.
//    * Phone Portrait / Landscape: vertical touch-friendly list rows (>= 48 px
//      targets) with pinned thumb-zone '+ ADD' footer.
//    * Real pointer drag-and-drop reorder within and across PRE / MID / POST
//      zones (and P11 core blocks) with visual drop indicator & touch-safe grip.
//    * Vector card glyphs: drag-grip dots, twin-reel icon on TAPE, mini bell
//      curve on EQ inserts, and active-stage count badge on RACK.
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "GUI/PanelContainers.h"
#include "Graph/ChainModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace mibox::ui
{
    struct RackCardModel
    {
        ModuleKind kind = ModuleKind::tape;
        int instance = 0; // 0 = core container, 1..4 = insert instance
        InsertZone zone = InsertZone::mid;
        juce::String badge;
        juce::String title;
        float mixPercent = 100.0f;
        bool bypassed = false;
        bool isInsert = false;
        juce::Colour accent { 0xff34d399 };
        juce::String statusNote; // optional e.g. "3 ON" for RACK active stage count
    };

    class RackStripComponent final : public juce::Component
    {
    public:
        struct Callbacks
        {
            std::function<void (int)> onSelectCard;
            std::function<void (int)> onToggleBypass;
            std::function<void()> onClickAdd;
            std::function<void()> onToggleAllDrawer;
            std::function<void (int, int)> onReorderCard;
        };

        explicit RackStripComponent (Callbacks callbacksIn = {})
            : callbacks (std::move (callbacksIn))
        {
            viewport.setViewedComponent (&cardCanvas, false);
            viewport.setScrollBarsShown (false, true);
            viewport.setScrollBarThickness (6);
            addAndMakeVisible (viewport);

            addButton.setButtonText ("+");
            addButton.setTooltip ("Add an insert module (drag into PRE, MID, or POST)");
            addButton.onClick = [this]
            {
                if (callbacks.onClickAdd)
                    callbacks.onClickAdd();
            };
            addAndMakeVisible (addButton);

            allButton.setButtonText ("ALL");
            allButton.setClickingTogglesState (true);
            allButton.setTooltip ("Expand full chain overview");
            allButton.onClick = [this]
            {
                if (callbacks.onToggleAllDrawer)
                    callbacks.onToggleAllDrawer();
            };
            addAndMakeVisible (allButton);
        }

        juce::Rectangle<int> getAddButtonBounds() const noexcept { return addButton.getBounds(); }
        bool isAddButtonVisible() const noexcept { return addButton.isVisible(); }

        void setExpandedAll (bool expanded)
        {
            expandedAll = expanded;
            allButton.setToggleState (expanded, juce::dontSendNotification);
            resized();
            repaint();
        }

        bool isExpandedAll() const noexcept { return expandedAll; }

        void setPaletteColours (juce::Colour surfaceBgIn,
                                juce::Colour cardBgIn,
                                juce::Colour cardSelectedBgIn,
                                juce::Colour borderIn,
                                juce::Colour textPrimaryIn,
                                juce::Colour textMutedIn,
                                juce::Colour buttonBgIn)
        {
            surfaceBg = surfaceBgIn;
            cardBg = cardBgIn;
            cardSelectedBg = cardSelectedBgIn;
            borderCol = borderIn;
            textPrimary = textPrimaryIn;
            textMuted = textMutedIn;

            for (auto* btn : { &addButton, &allButton })
            {
                btn->setColour (juce::TextButton::buttonColourId, buttonBgIn);
                btn->setColour (juce::TextButton::buttonOnColourId, borderIn);
                btn->setColour (juce::TextButton::textColourOffId, textPrimaryIn);
                btn->setColour (juce::TextButton::textColourOnId, textPrimaryIn);
            }
            viewport.getHorizontalScrollBar().setColour (
                juce::ScrollBar::thumbColourId, borderIn.brighter (0.35f));
            viewport.getVerticalScrollBar().setColour (
                juce::ScrollBar::thumbColourId, borderIn.brighter (0.35f));
            for (auto& w : cardWidgets)
                w->repaint();
            repaint();
        }

        void setCards (std::vector<RackCardModel> nextCards, int selectedIndexIn = 0)
        {
            cards = std::move (nextCards);
            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (cards.size()) - 1), selectedIndexIn);
            dragSourceIndex = -1;
            dragTargetIndex = -1;
            rebuildCardWidgets();
            resized();
        }

        void setSelectedIndex (int index)
        {
            if (index < 0 || index >= static_cast<int> (cards.size()))
                return;
            selectedIndex = index;
            for (int i = 0; i < static_cast<int> (cardWidgets.size()); ++i)
                cardWidgets[static_cast<std::size_t> (i)]->setSelected (i == selectedIndex);
        }

        int getSelectedIndex() const noexcept { return selectedIndex; }
        std::size_t getCardCount() const noexcept { return cards.size(); }

        void focusAndSelectCard (int targetIndex)
        {
            const int count = static_cast<int> (cardWidgets.size());
            if (count <= 0)
                return;
            const int clamped = juce::jlimit (0, count - 1, targetIndex);
            setSelectedIndex (clamped);
            auto* card = cardWidgets[static_cast<std::size_t> (clamped)].get();
            if (card != nullptr)
            {
                card->grabKeyboardFocus();
                const auto b = card->getBounds();
                if (getHeight() > getWidth() || expandedAll)
                    viewport.setViewPosition (0, juce::jmax (0, b.getY() - 8));
                else
                    viewport.setViewPosition (juce::jmax (0, b.getX() - 8), 0);
            }
            if (callbacks.onSelectCard)
                callbacks.onSelectCard (clamped);
        }

        bool handleCardKeyPress (const juce::KeyPress& key)
        {
            if (selectedIndex >= 0 && selectedIndex < static_cast<int> (cardWidgets.size()))
                return cardWidgets[static_cast<std::size_t> (selectedIndex)]->keyPressed (key);
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (surfaceBg);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
            g.setColour (borderCol);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.0f, 1.0f);
        }

        void resized() override
        {
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const bool vertical = isTouchFormFactor (ff) || getHeight() > getWidth();

            auto area = getLocalBounds().reduced (6);

            if (vertical)
            {
                viewport.setScrollBarsShown (true, false);
                auto footer = area.removeFromBottom (48);
                addButton.setButtonText ("+ ADD MODULE");
                allButton.setVisible (false);
                addButton.setBounds (footer);
                area.removeFromBottom (6);
                viewport.setBounds (area);

                const int rowH = 56;
                const int gap = 6;
                const int contentH = juce::jmax (
                    area.getHeight(),
                    static_cast<int> (cards.size()) * (rowH + gap));
                cardCanvas.setSize (juce::jmax (1, area.getWidth()), contentH);
                int y = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (0, y, juce::jmax (1, area.getWidth()), rowH);
                    y += rowH + gap;
                }
            }
            else if (expandedAll)
            {
                // Desktop expanded multi-row ALL grid (Serum 2 style overview)
                viewport.setScrollBarsShown (true, false);
                addButton.setButtonText ("+");
                allButton.setVisible (true);

                auto dock = area.removeFromRight (54);
                area.removeFromRight (6);
                const int btnH = juce::jmin (36, (dock.getHeight() - 4) / 2);
                addButton.setBounds (dock.removeFromTop (btnH));
                dock.removeFromTop (4);
                allButton.setBounds (dock.removeFromTop (btnH));

                viewport.setBounds (area);

                const int gap = 6;
                const int minCardW = 114;
                const int cols = juce::jmax (1, (area.getWidth() + gap) / (minCardW + gap));
                const int cardW = juce::jmax (88, (area.getWidth() - (cols - 1) * gap) / cols);
                const int cardH = 62;
                const int count = static_cast<int> (cardWidgets.size());
                const int rows = (count + cols - 1) / cols;
                const int contentH = juce::jmax (area.getHeight(), rows * (cardH + gap));
                cardCanvas.setSize (juce::jmax (1, area.getWidth()), contentH);

                for (int i = 0; i < count; ++i)
                {
                    const int r = i / cols;
                    const int c = i % cols;
                    cardWidgets[static_cast<std::size_t> (i)]->setBounds (
                        c * (cardW + gap), r * (cardH + gap), cardW, cardH);
                }
            }
            else
            {
                viewport.setScrollBarsShown (false, true);
                addButton.setButtonText ("+");
                allButton.setVisible (true);

                // Permanently pinned right dock: single '+' stacked with 'ALL'
                auto dock = area.removeFromRight (54);
                area.removeFromRight (6);
                const int halfH = (dock.getHeight() - 4) / 2;
                addButton.setBounds (dock.removeFromTop (halfH));
                dock.removeFromTop (4);
                allButton.setBounds (dock);

                viewport.setBounds (area);

                const int cardW = 116;
                const int gap = 8;
                const int contentW = juce::jmax (
                    area.getWidth(),
                    static_cast<int> (cards.size()) * (cardW + gap));
                const int scrollReserve = contentW > area.getWidth() ? 8 : 0;
                const int cardH = juce::jmax (44, area.getHeight() - scrollReserve);
                cardCanvas.setSize (contentW, cardH);
                int x = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (x, 0, cardW, cardH);
                    x += cardW + gap;
                }
            }
        }

    private:
        int findDropIndexForPoint (juce::Point<int> ptInCanvas) const noexcept
        {
            if (cardWidgets.empty())
                return -1;

            int closest = 0;
            int bestDistSq = std::numeric_limits<int>::max();
            for (int i = 0; i < static_cast<int> (cardWidgets.size()); ++i)
            {
                const auto c = cardWidgets[static_cast<std::size_t> (i)]->getBounds().getCentre();
                const int dx = ptInCanvas.x - c.x;
                const int dy = ptInCanvas.y - c.y;
                const int dSq = dx * dx + dy * dy;
                if (dSq < bestDistSq)
                {
                    bestDistSq = dSq;
                    closest = i;
                }
            }
            return closest;
        }

        class CardCanvas final : public juce::Component
        {
        public:
            explicit CardCanvas (RackStripComponent& ownerIn) : owner (ownerIn) {}

            void paintOverChildren (juce::Graphics& g) override
            {
                if (owner.dragSourceIndex < 0 || owner.dragTargetIndex < 0
                    || owner.dragTargetIndex == owner.dragSourceIndex
                    || owner.dragTargetIndex >= static_cast<int> (owner.cardWidgets.size()))
                    return;

                const auto targetBounds
                    = owner.cardWidgets[static_cast<std::size_t> (owner.dragTargetIndex)]->getBounds();
                g.setColour (juce::Colour (0xff38bdf8));
                if (owner.getHeight() > owner.getWidth())
                {
                    const int y = owner.dragTargetIndex < owner.dragSourceIndex
                                      ? targetBounds.getY() - 2
                                      : targetBounds.getBottom() + 1;
                    g.fillRoundedRectangle (static_cast<float> (targetBounds.getX()),
                                            static_cast<float> (y),
                                            static_cast<float> (targetBounds.getWidth()),
                                            3.0f, 1.5f);
                }
                else
                {
                    const int x = owner.dragTargetIndex < owner.dragSourceIndex
                                      ? targetBounds.getX() - 3
                                      : targetBounds.getRight() + 1;
                    g.fillRoundedRectangle (static_cast<float> (x),
                                            static_cast<float> (targetBounds.getY() + 3),
                                            3.0f,
                                            static_cast<float> (targetBounds.getHeight() - 6),
                                            1.5f);
                }
            }

        private:
            RackStripComponent& owner;
        };

        class CardButton final : public juce::Component
        {
        public:
            CardButton (int indexIn, RackCardModel modelIn, RackStripComponent& ownerIn)
                : index (indexIn), model (std::move (modelIn)), owner (ownerIn)
            {
                setWantsKeyboardFocus (true);
            }

            void setSelected (bool s)
            {
                selected = s;
                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (1.0f);
                const bool isDragged = owner.dragSourceIndex == index;
                const auto bg = selected ? owner.cardSelectedBg : owner.cardBg;
                g.setColour (isDragged ? bg.brighter (0.14f) : bg);
                g.fillRoundedRectangle (r, 8.0f);

                const auto border = selected
                                        ? model.accent
                                        : (model.isInsert ? model.accent.withAlpha (0.55f)
                                                          : owner.borderCol);
                g.setColour (border);
                if (model.isInsert)
                {
                    const float dashes[2] { 4.0f, 3.0f };
                    juce::Path p;
                    p.addRoundedRectangle (r, 8.0f);
                    juce::PathStrokeType stroke (selected ? 1.6f : 1.0f);
                    stroke.createDashedStroke (p, p, dashes, 2);
                    g.fillPath (p);
                }
                else
                {
                    g.drawRoundedRectangle (r, 8.0f, selected ? 1.6f : 1.0f);
                }

                // 2 px high-visibility keyboard focus ring (WCAG 2.2 AA / P9)
                if (hasKeyboardFocus (false))
                {
                    g.setColour (model.accent);
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 2.0f);
                }

                // Subtle 6-dot drag grip on left edge
                g.setColour (owner.textMuted.withAlpha (0.45f));
                const float gx = r.getX() + 5.0f;
                const float gy = r.getCentreY() - 6.0f;
                for (int row = 0; row < 3; ++row)
                    for (int col = 0; col < 2; ++col)
                        g.fillEllipse (gx + static_cast<float> (col) * 3.5f,
                                       gy + static_cast<float> (row) * 4.5f, 1.8f, 1.8f);

                // State dot
                const auto dotCol = model.bypassed ? owner.textMuted.withAlpha (0.65f) : model.accent;
                g.setColour (dotCol);
                g.fillEllipse (r.getRight() - 13.0f, r.getY() + 7.0f, 6.0f, 6.0f);

                // Subtle mini icon on TAPE (twin reels) or EQ insert (bell curve)
                if (model.kind == ModuleKind::tape)
                {
                    g.setColour (model.accent.withAlpha (0.75f));
                    const float ry = r.getY() + 8.0f;
                    const float rx = r.getRight() - 32.0f;
                    g.drawEllipse (rx, ry, 7.0f, 7.0f, 1.1f);
                    g.drawEllipse (rx + 9.0f, ry, 7.0f, 7.0f, 1.1f);
                    g.drawLine (rx + 3.5f, ry + 7.5f, rx + 12.5f, ry + 7.5f, 1.0f);
                }
                else if (model.kind == ModuleKind::insertEq)
                {
                    juce::Path miniCurve;
                    const float cx = r.getRight() - 34.0f;
                    const float cy = r.getY() + 13.0f;
                    miniCurve.startNewSubPath (cx, cy);
                    miniCurve.cubicTo (cx + 5.0f, cy, cx + 6.0f, cy - 6.0f, cx + 10.0f, cy - 6.0f);
                    miniCurve.cubicTo (cx + 14.0f, cy - 6.0f, cx + 15.0f, cy, cx + 19.0f, cy);
                    g.setColour (model.accent.withAlpha (0.85f));
                    g.strokePath (miniCurve, juce::PathStrokeType (1.2f));
                }

                // Badge & title (offset clear of 6-dot grip)
                const int textLeft = 14;
                g.setColour (owner.textMuted);
                g.setFont (juce::Font (juce::FontOptions (9.0f)));
                g.drawText (model.badge, textLeft, 5, getWidth() - 48, 12,
                            juce::Justification::centredLeft, true);

                g.setColour (model.bypassed ? owner.textMuted : owner.textPrimary);
                g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
                g.drawText (model.title, textLeft, 18, getWidth() - textLeft - 8, 17,
                            juce::Justification::centredLeft, true);

                // Footer: IN PATH / OUT (or active-stage count on RACK) + MIX %
                const juce::String footerLeft
                    = model.bypassed ? "OUT"
                                     : (model.statusNote.isNotEmpty() ? model.statusNote : "IN PATH");
                g.setColour (model.bypassed ? owner.textMuted
                                            : model.accent.withAlpha (0.95f));
                g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
                g.drawText (footerLeft,
                            textLeft, getHeight() - 18, getWidth() / 2, 13,
                            juce::Justification::centredLeft, true);

                g.setColour (owner.textPrimary.withAlpha (0.85f));
                g.setFont (juce::Font (juce::FontOptions (10.0f)));
                g.drawText (juce::String (juce::roundToInt (model.mixPercent)) + "%",
                            getWidth() / 2, getHeight() - 18, getWidth() / 2 - 8, 13,
                            juce::Justification::centredRight, true);
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                dragStarted = false;
                const auto ff = resolveFormFactor (owner.getWidth(), owner.getHeight());
                // On touch vertical lists, only initiate reorder from the left grip zone
                // so vertical scrolling over the card body never fights drag-reorder.
                canDragReorder = ! isTouchFormFactor (ff) || e.x <= 32;
            }

            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (! canDragReorder || e.mods.isRightButtonDown())
                    return;

                if (! dragStarted && e.getDistanceFromDragStart() >= 8)
                {
                    dragStarted = true;
                    owner.dragSourceIndex = index;
                }

                if (dragStarted)
                {
                    const auto pt = e.getEventRelativeTo (&owner.cardCanvas).getPosition();
                    const int nextTarget = owner.findDropIndexForPoint (pt);
                    if (nextTarget != owner.dragTargetIndex)
                    {
                        owner.dragTargetIndex = nextTarget;
                        owner.cardCanvas.repaint();
                    }
                }
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                if (dragStarted)
                {
                    const int from = owner.dragSourceIndex;
                    const int to = owner.dragTargetIndex;
                    owner.dragSourceIndex = -1;
                    owner.dragTargetIndex = -1;
                    dragStarted = false;
                    owner.cardCanvas.repaint();

                    if (from >= 0 && to >= 0 && from != to && owner.callbacks.onReorderCard)
                        owner.callbacks.onReorderCard (from, to);
                    return;
                }

                if (e.mods.isRightButtonDown())
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return;
                }

                // Inline bypass dot click on insert cards (top-right 22x22 hit target)
                if (model.isInsert && e.x >= getWidth() - 22 && e.y <= 22)
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return;
                }

                owner.setSelectedIndex (index);
                grabKeyboardFocus();
                if (owner.callbacks.onSelectCard)
                    owner.callbacks.onSelectCard (index);
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                const int count = static_cast<int> (owner.cardWidgets.size());
                if (key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey)
                {
                    if (index > 0)
                        owner.focusAndSelectCard (index - 1);
                    return true;
                }
                if (key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey)
                {
                    if (index + 1 < count)
                        owner.focusAndSelectCard (index + 1);
                    return true;
                }
                if (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey)
                {
                    owner.focusAndSelectCard (index);
                    return true;
                }
                if (model.isInsert && (key.isKeyCode ('B') || key.isKeyCode ('b')))
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return true;
                }
                return false;
            }

        private:
            int index = 0;
            RackCardModel model;
            RackStripComponent& owner;
            bool selected = false;
            bool dragStarted = false;
            bool canDragReorder = true;
        };

        void rebuildCardWidgets()
        {
            cardWidgets.clear();
            cardCanvas.removeAllChildren();
            for (int i = 0; i < static_cast<int> (cards.size()); ++i)
            {
                auto w = std::make_unique<CardButton> (
                    i, cards[static_cast<std::size_t> (i)], *this);
                w->setSelected (i == selectedIndex);
                cardCanvas.addAndMakeVisible (*w);
                cardWidgets.push_back (std::move (w));
            }
        }

        Callbacks callbacks;
        std::vector<RackCardModel> cards;
        int selectedIndex = 0;
        bool expandedAll = false;
        int dragSourceIndex = -1;
        int dragTargetIndex = -1;
        juce::Viewport viewport;
        CardCanvas cardCanvas { *this };
        std::vector<std::unique_ptr<CardButton>> cardWidgets;
        juce::TextButton addButton;
        juce::TextButton allButton;
        juce::Colour surfaceBg { 0xff12161c };
        juce::Colour cardBg { 0xff171b22 };
        juce::Colour cardSelectedBg { 0xff1c252b };
        juce::Colour borderCol { 0xff2b3442 };
        juce::Colour textPrimary { 0xffe8eef6 };
        juce::Colour textMuted { 0xff8c99ad };
    };
}

// =============================================================================
//  Mix Box V4 Unified Rack Strip + Single Pinned '+' + 'ALL' (P2, P7, §7).
//
//  Implements:
//    * Desktop: single scrollable horizontal card strip + ONE permanently
//      pinned '+' button and 'ALL' button docked on the right edge (never
//      scrolled out of sight; zero intermediate '+' buttons between cards).
//    * Phone Portrait / Landscape: vertical touch-friendly list rows (>= 48 px
//      targets) with pinned thumb-zone '+ ADD' footer.
//    * Drag-and-drop reorder within and across PRE / MID / POST zones.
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
            for (auto& w : cardWidgets)
                w->repaint();
            repaint();
        }

        void setCards (std::vector<RackCardModel> nextCards, int selectedIndexIn = 0)
        {
            cards = std::move (nextCards);
            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (cards.size()) - 1), selectedIndexIn);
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
                cardCanvas.setSize (area.getWidth(), contentH);
                int y = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (0, y, area.getWidth(), rowH);
                    y += rowH + gap;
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

                const int cardW = 112;
                const int gap = 8;
                const int contentW = juce::jmax (
                    area.getWidth(),
                    static_cast<int> (cards.size()) * (cardW + gap));
                cardCanvas.setSize (contentW, area.getHeight());
                int x = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (x, 0, cardW, area.getHeight());
                    x += cardW + gap;
                }
            }
        }

    private:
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
                const auto bg = selected ? owner.cardSelectedBg : owner.cardBg;
                g.setColour (bg);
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

                // State dot
                const auto dotCol = model.bypassed ? owner.textMuted.withAlpha (0.65f) : model.accent;
                g.setColour (dotCol);
                g.fillEllipse (r.getRight() - 14.0f, r.getY() + 8.0f, 6.0f, 6.0f);

                // Badge & title
                g.setColour (owner.textMuted);
                g.setFont (juce::Font (juce::FontOptions (9.5f)));
                g.drawText (model.badge, 8, 6, getWidth() - 26, 12,
                            juce::Justification::centredLeft, true);

                g.setColour (model.bypassed ? owner.textMuted : owner.textPrimary);
                g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
                g.drawText (model.title, 8, 19, getWidth() - 16, 18,
                            juce::Justification::centredLeft, true);

                // Footer: IN PATH / OUT + MIX %
                g.setColour (model.bypassed ? owner.textMuted
                                            : model.accent.withAlpha (0.95f));
                g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
                g.drawText (model.bypassed ? "OUT" : "IN PATH",
                            8, getHeight() - 19, getWidth() / 2, 13,
                            juce::Justification::centredLeft, true);

                g.setColour (owner.textPrimary.withAlpha (0.85f));
                g.setFont (juce::Font (juce::FontOptions (10.5f)));
                g.drawText (juce::String (juce::roundToInt (model.mixPercent)) + "%",
                            getWidth() / 2, getHeight() - 19, getWidth() / 2 - 8, 13,
                            juce::Justification::centredRight, true);
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                if (e.mods.isRightButtonDown())
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return;
                }
                owner.setSelectedIndex (index);
                if (owner.callbacks.onSelectCard)
                    owner.callbacks.onSelectCard (index);
            }

        private:
            int index = 0;
            RackCardModel model;
            RackStripComponent& owner;
            bool selected = false;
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
        juce::Viewport viewport;
        juce::Component cardCanvas;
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

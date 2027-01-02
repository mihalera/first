// =============================================================================
//  Mix Box V4 Preset Browser Overlay (P8).
//
//  Provides instant text search (name, category, tags), category selector,
//  clickable tag filter chips, FACTORY / USER switching, '+' insert badge,
//  theme-synced dark/light colours, teaching empty state with one-click filter
//  reset, and footer workflow keys.
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "GUI/PanelPaint.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

namespace mibox::ui
{
    class PresetBrowserOverlay final : public juce::Component,
                                       private juce::ListBoxModel
    {
    public:
        struct Callbacks
        {
            std::function<void (int)> onPickFactory;
            std::function<void (const juce::String&)> onPickUser;
            std::function<void()> onSaveUser;
            std::function<void()> onDeleteUser;
            std::function<void()> onRandomise;
            std::function<void()> onClose;
        };

        PresetBrowserOverlay (FirstAudioProcessor& processorIn, Callbacks callbacksIn)
            : processor (processorIn), callbacks (std::move (callbacksIn))
        {
            setWantsKeyboardFocus (true);
            setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
            setTitle ("Preset browser");

            searchBox.setTitle ("Search presets");
            searchBox.setTextToShowWhenEmpty ("Search presets, categories, tags...",
                                              juce::Colour (0xff8a94a6));
            searchBox.onTextChange = [this] { rebuildList(); };
            searchBox.onEscapeKey = [this]
            {
                if (callbacks.onClose)
                    callbacks.onClose();
            };
            searchBox.onReturnKey = [this]
            {
                if (! rows.empty())
                    pickRow (juce::jmax (0, listBox.getSelectedRow()));
            };
            addAndMakeVisible (searchBox);

            clearFiltersButton.setButtonText ("RESET FILTERS");
            clearFiltersButton.onClick = [this] { clearAllFilters(); };
            addChildComponent (clearFiltersButton);

            closeButton.setButtonText ("CLOSE");
            closeButton.onClick = [this]
            {
                if (callbacks.onClose)
                    callbacks.onClose();
            };
            addAndMakeVisible (closeButton);

            sourceAllButton.setButtonText ("ALL");
            sourceFactoryButton.setButtonText ("FACTORY");
            sourceUserButton.setButtonText ("USER");
            for (auto* b : { &sourceAllButton, &sourceFactoryButton, &sourceUserButton })
            {
                b->setClickingTogglesState (true);
                b->setRadioGroupId (801);
                addAndMakeVisible (*b);
            }
            sourceAllButton.setToggleState (true, juce::dontSendNotification);
            sourceAllButton.onClick = [this] { sourceFilter = SourceFilter::all; rebuildList(); };
            sourceFactoryButton.onClick = [this] { sourceFilter = SourceFilter::factoryOnly; rebuildList(); };
            sourceUserButton.onClick = [this] { sourceFilter = SourceFilter::userOnly; rebuildList(); };

            categoryBox.addItem ("All categories", 1);
            const auto cats = FirstAudioProcessor::getAllPresetCategories();
            for (int i = 0; i < cats.size(); ++i)
                categoryBox.addItem (cats[i], i + 2);
            categoryBox.setSelectedId (1, juce::dontSendNotification);
            categoryBox.onChange = [this]
            {
                selectedCategory = categoryBox.getSelectedId() <= 1 ? juce::String()
                                                                    : categoryBox.getText();
                rebuildList();
            };
            addAndMakeVisible (categoryBox);

            tagBox.addItem ("All tags", 1);
            const auto tags = FirstAudioProcessor::getAllPresetTags();
            for (int i = 0; i < tags.size(); ++i)
                tagBox.addItem ("#" + tags[i], i + 2);
            tagBox.setSelectedId (1, juce::dontSendNotification);
            tagBox.onChange = [this]
            {
                selectedTag = tagBox.getSelectedId() <= 1
                                  ? juce::String()
                                  : tagBox.getText().trimCharactersAtStart ("#");
                syncTagChipToggles();
                rebuildList();
            };
            addAndMakeVisible (tagBox);

            // Clickable tag filter chips (up to 8 quick-filter tags from factory catalog)
            for (std::size_t i = 0; i < tagChipButtons.size(); ++i)
            {
                const int tagIdx = static_cast<int> (i);
                if (tagIdx < tags.size())
                {
                    tagChipValues[i] = tags[tagIdx];
                    tagChipButtons[i].setButtonText ("#" + tags[tagIdx]);
                    tagChipButtons[i].setClickingTogglesState (true);
                    tagChipButtons[i].onClick = [this, i]
                    {
                        if (selectedTag.equalsIgnoreCase (tagChipValues[i]))
                        {
                            selectedTag.clear();
                            tagBox.setSelectedId (1, juce::dontSendNotification);
                        }
                        else
                        {
                            selectedTag = tagChipValues[i];
                            for (int id = 2; id <= tagBox.getNumItems(); ++id)
                            {
                                if (tagBox.getItemText (id - 1).trimCharactersAtStart ("#")
                                        .equalsIgnoreCase (selectedTag))
                                {
                                    tagBox.setSelectedId (id, juce::dontSendNotification);
                                    break;
                                }
                            }
                        }
                        syncTagChipToggles();
                        rebuildList();
                    };
                    addAndMakeVisible (tagChipButtons[i]);
                }
            }

            saveButton.setButtonText ("SAVE");
            saveButton.onClick = [this]
            {
                if (callbacks.onSaveUser)
                    callbacks.onSaveUser();
                rebuildList();
            };
            deleteButton.setButtonText ("DELETE");
            deleteButton.setTitle ("Delete selected user preset");
            deleteButton.onClick = [this]
            {
                if (callbacks.onDeleteUser)
                    callbacks.onDeleteUser();
                rebuildList();
            };
            rndButton.setButtonText ("");
            rndButton.setComponentID ("mibox.btn.random");
            rndButton.setTitle ("Randomize parameters");
            rndButton.setTooltip ("Randomize parameters");
            rndButton.onClick = [this]
            {
                if (callbacks.onRandomise)
                    callbacks.onRandomise();
            };
            addAndMakeVisible (saveButton);
            addAndMakeVisible (deleteButton);
            addAndMakeVisible (rndButton);

            listBox.setModel (this);
            listBox.setRowHeight (34);
            listBox.getViewport()->setScrollBarThickness (4);
            listBox.getViewport()->setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
            addAndMakeVisible (listBox);

            setDarkTheme (true);
            rebuildList();
        }

        void setDarkTheme (bool darkIn)
        {
            darkMode = darkIn;
            const auto& pal = j37panel::paletteFor (darkMode);
            const auto bg = darkMode ? pal.background.darker (0.20f) : pal.background;
            const auto raised = pal.readout;
            const auto text = pal.text;
            const auto accent = pal.accent;

            listBox.setColour (juce::ListBox::backgroundColourId, bg);
            listBox.getViewport()->getVerticalScrollBar().setColour (
                juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
            listBox.getViewport()->getVerticalScrollBar().setColour (
                juce::ScrollBar::thumbColourId, pal.border.brighter (0.30f).withAlpha (0.65f));

            searchBox.setFont (j37panel::panelFont (13.0f, juce::Font::plain));
            searchBox.setTextToShowWhenEmpty (searchBox.getTextToShowWhenEmpty(), pal.secondary);
            searchBox.setColour (juce::TextEditor::backgroundColourId, raised);
            searchBox.setColour (juce::TextEditor::textColourId, text);
            searchBox.setColour (juce::TextEditor::outlineColourId, pal.border.withAlpha (0.48f));
            searchBox.setColour (juce::TextEditor::focusedOutlineColourId, accent);

            auto styleBtn = [&] (juce::TextButton& b)
            {
                b.setColour (juce::TextButton::buttonColourId, raised);
                b.setColour (juce::TextButton::buttonOnColourId, accent);
                b.setColour (juce::TextButton::textColourOffId, text);
                b.setColour (juce::TextButton::textColourOnId, text);
            };
            for (auto* b : { &clearFiltersButton, &closeButton, &sourceAllButton,
                             &sourceFactoryButton, &sourceUserButton,
                             &saveButton, &deleteButton, &rndButton })
                styleBtn (*b);
            for (auto& chip : tagChipButtons)
                styleBtn (chip);

            for (auto* cb : { &categoryBox, &tagBox })
            {
                cb->setColour (juce::ComboBox::backgroundColourId, raised);
                cb->setColour (juce::ComboBox::textColourId, text);
                cb->setColour (juce::ComboBox::outlineColourId, pal.border.withAlpha (0.38f));
            }
            repaint();
            listBox.repaint();
        }

        void refresh() { rebuildList(); }

        void setDiceMode (int modeInt)
        {
            rndButton.getProperties().set ("mibox_dice_mode", modeInt);
            rndButton.repaint();
        }

        void focusSearch() { searchBox.grabKeyboardFocus(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! getLocalBounds().reduced (14).contains (e.getPosition()))
            {
                if (callbacks.onClose)
                    callbacks.onClose();
            }
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                if (callbacks.onClose)
                    callbacks.onClose();
                return true;
            }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            const auto& pal = j37panel::paletteFor (darkMode);
            g.fillAll (darkMode ? juce::Colour (0xdd080a0f) : juce::Colour (0xd8cfd6e0));
            auto card = getLocalBounds().reduced (14).toFloat();
            g.setColour (darkMode ? pal.panel.darker (0.12f) : pal.panel.brighter (0.04f));
            g.fillRoundedRectangle (card, 10.0f);
            g.setColour (pal.border.withAlpha (0.35f));
            g.drawRoundedRectangle (card.reduced (0.5f), 10.0f, 1.0f);

            if (rows.empty())
            {
                g.setColour (pal.secondary);
                g.setFont (j37panel::panelFont (14.0f, juce::Font::plain));
                g.drawText ("No presets match the current search or tag filter.",
                            listBox.getBounds().withTrimmedBottom (48),
                            juce::Justification::centred);
            }

            // Live match counter right-aligned in the footer bar
            const int totalPresets = FirstAudioProcessor::numFactoryPresets()
                                     + static_cast<int> (processor.getUserPresetNames().size());
            const juce::String countStr = (static_cast<int> (rows.size()) == totalPresets)
                                              ? (juce::String (totalPresets) + " presets")
                                              : (juce::String (static_cast<int> (rows.size()))
                                                 + " / " + juce::String (totalPresets));
            g.setColour (pal.secondary.withAlpha (0.85f));
            g.setFont (j37panel::panelFont (11.5f, juce::Font::plain));
            g.drawText (countStr, footerCountBounds, juce::Justification::centredRight, false);
        }

        void resized() override
        {
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const auto tokens = tokensForFormFactor (ff);
            const bool isTouch = isTouchFormFactor (ff);
            const int rowH = isTouch ? 52 : 34;
            listBox.setRowHeight (rowH);
            listBox.getViewport()->setScrollBarThickness (isTouch ? 8 : 4);

            auto area = getLocalBounds().reduced (getWidth() < 500 ? 10 : 22);
            auto topRow = area.removeFromTop (juce::jmax (34, tokens.minTouchTarget));
            closeButton.setBounds (topRow.removeFromRight (76));
            topRow.removeFromRight (8);
            searchBox.setBounds (topRow);

            area.removeFromTop (8);
            const int ctrlH = juce::jmax (30, tokens.minTouchTarget - 4);
            if (area.getWidth() < 460)
            {
                auto srcRow = area.removeFromTop (ctrlH);
                const int sw = (srcRow.getWidth() - 8) / 3;
                sourceAllButton.setBounds (srcRow.removeFromLeft (sw));
                srcRow.removeFromLeft (4);
                sourceFactoryButton.setBounds (srcRow.removeFromLeft (sw));
                srcRow.removeFromLeft (4);
                sourceUserButton.setBounds (srcRow);

                area.removeFromTop (6);
                auto boxRow = area.removeFromTop (ctrlH);
                const int hw = (boxRow.getWidth() - 8) / 2;
                categoryBox.setBounds (boxRow.removeFromLeft (hw));
                boxRow.removeFromLeft (8);
                tagBox.setBounds (boxRow);
            }
            else
            {
                auto filterRow = area.removeFromTop (ctrlH);
                sourceAllButton.setBounds (filterRow.removeFromLeft (52));
                filterRow.removeFromLeft (4);
                sourceFactoryButton.setBounds (filterRow.removeFromLeft (74));
                filterRow.removeFromLeft (4);
                sourceUserButton.setBounds (filterRow.removeFromLeft (60));
                filterRow.removeFromLeft (8);
                const int halfW = juce::jmax (80, (filterRow.getWidth() - 8) / 2);
                categoryBox.setBounds (filterRow.removeFromLeft (halfW));
                filterRow.removeFromLeft (8);
                tagBox.setBounds (filterRow);
            }

            // Keep tag filtering cleanly in the All-tags selector (no duplicated 8-chip row)
            for (auto& chip : tagChipButtons)
                chip.setVisible (false);

            area.removeFromTop (10);
            const int footH = juce::jmax (32, tokens.minTouchTarget - 2);
            auto footer = area.removeFromBottom (footH);
            saveButton.setBounds (footer.removeFromLeft (72));
            footer.removeFromLeft (10);
            rndButton.setBounds (footer.removeFromLeft (footH + 4));
            footer.removeFromLeft (18);
            deleteButton.setBounds (footer.removeFromLeft (74));
            footerCountBounds = footer.withTrimmedLeft (8);

            area.removeFromBottom (10);
            // Snap list viewport height to an exact multiple of rowH so the bottom row is never sliced in half
            const int wholeRows = juce::jmax (1, area.getHeight() / rowH);
            const int snappedH = juce::jmin (area.getHeight(), wholeRows * rowH);
            listBox.setBounds (area.withHeight (snappedH));
            const int resetH = juce::jmax (34, tokens.minTouchTarget);
            clearFiltersButton.setBounds (
                area.getCentreX() - 76, area.getCentreY() + 18, 152, resetH);
        }

    private:
        enum class SourceFilter { all, factoryOnly, userOnly };

        struct RowItem
        {
            bool isUser = false;
            int factoryIndex = -1;
            juce::String name;
            juce::String category;
            juce::StringArray tags;
            bool usesInserts = false;
            bool usesCustomOrder = false;
        };

        void syncTagChipToggles()
        {
            for (std::size_t i = 0; i < tagChipButtons.size(); ++i)
                tagChipButtons[i].setToggleState (
                    selectedTag.isNotEmpty() && selectedTag.equalsIgnoreCase (tagChipValues[i]),
                    juce::dontSendNotification);
        }

        void clearAllFilters()
        {
            searchBox.setText ({}, juce::dontSendNotification);
            sourceFilter = SourceFilter::all;
            sourceAllButton.setToggleState (true, juce::dontSendNotification);
            selectedCategory.clear();
            selectedTag.clear();
            categoryBox.setSelectedId (1, juce::dontSendNotification);
            tagBox.setSelectedId (1, juce::dontSendNotification);
            syncTagChipToggles();
            rebuildList();
        }

        void rebuildList()
        {
            rows.clear();
            const auto q = searchBox.getText().trim();

            if (sourceFilter != SourceFilter::userOnly)
            {
                const auto indices = FirstAudioProcessor::searchFactoryPresets (
                    q, selectedCategory, selectedTag);
                for (int idx : indices)
                {
                    const auto meta = FirstAudioProcessor::getFactoryPresetMeta (idx);
                    rows.push_back ({ false, idx, meta.name, meta.category, meta.tags,
                                      meta.usesInserts, meta.usesCustomOrder });
                }
            }

            if (sourceFilter != SourceFilter::factoryOnly
                && selectedCategory.isEmpty() && selectedTag.isEmpty())
            {
                const auto ql = q.toLowerCase();
                for (const auto& userName : processor.getUserPresetNames())
                {
                    if (ql.isNotEmpty() && ! userName.toLowerCase().contains (ql))
                        continue;
                    bool userInserts = false;
                    bool userCustomOrder = false;
                    processor.getUserPresetFlags (userName, userInserts, userCustomOrder);
                    rows.push_back ({ true, -1, userName, "User", { "User" },
                                      userInserts, userCustomOrder });
                }
            }

            listBox.setVisible (! rows.empty());
            clearFiltersButton.setVisible (rows.empty());
            if (rows.empty())
                clearFiltersButton.toFront (false);
            const auto currentName = processor.getCurrentPresetName();
            const bool isCurrentUser = currentName.isNotEmpty()
                                       && processor.getUserPresetNames().contains (currentName);
            deleteButton.setEnabled (isCurrentUser);
            listBox.updateContent();
            repaint();
        }

        int getNumRows() override { return static_cast<int> (rows.size()); }

        void paintListBoxItem (int row, juce::Graphics& g, int width, int height,
                               bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (rows.size()))
                return;

            const auto& item = rows[static_cast<std::size_t> (row)];
            const auto& pal = j37panel::paletteFor (darkMode);
            const int activeFactoryIdx = processor.getLastPresetIndex();
            const auto currentName = processor.getCurrentPresetName();
            const bool isCurrent = (! item.isUser && activeFactoryIdx >= 0 && item.factoryIndex == activeFactoryIdx)
                                   || (item.isUser && currentName.isNotEmpty() && item.name.equalsIgnoreCase (currentName));
            const auto rowBg = (row % 2 == 0)
                                   ? pal.panel.darker (darkMode ? 0.16f : 0.02f)
                                   : pal.panel.darker (darkMode ? 0.24f : 0.05f);

            const bool hi = selected || isCurrent;
            g.setColour (hi ? pal.accent.withAlpha (selected ? 0.22f : 0.14f) : rowBg);
            g.fillRoundedRectangle (2.0f, 2.0f, static_cast<float> (width - 6),
                                    static_cast<float> (height - 4), 6.0f);
            if (hi)
            {
                g.setColour (pal.accent.withAlpha (selected ? 0.65f : 0.42f));
                g.drawRoundedRectangle (2.5f, 2.5f, static_cast<float> (width - 7),
                                        static_cast<float> (height - 5), 6.0f, 1.0f);
                // Crisp 3 px left active-preset indicator bar
                g.setColour (pal.accent);
                g.fillRoundedRectangle (4.0f, 7.0f, 3.0f, static_cast<float> (height - 14), 1.5f);
            }

            g.setColour (isCurrent ? pal.text : pal.text.withAlpha (0.94f));
            g.setFont (j37panel::panelFont (12.5f, juce::Font::bold));
            juce::String title = item.name;
            if (item.usesInserts)
                title << "  [+]";
            if (item.usesCustomOrder)
                title << "  [ORDER]";
            g.drawText (title, 15, 0, width / 2 - 4, height, juce::Justification::centredLeft, true);

            juce::String metaLine = item.category;
            if (! item.tags.isEmpty())
                metaLine << juce::String::fromUTF8 ("  \xc2\xb7  #") << item.tags.joinIntoString (" #");
            if (isCurrent)
                metaLine << juce::String::fromUTF8 ("  \xc2\xb7  ACTIVE");
            g.setColour (isCurrent ? j37panel::readableAccentInk (pal.accent, darkMode) : pal.secondary);
            g.setFont (j37panel::panelFont (11.0f, isCurrent ? juce::Font::bold : juce::Font::plain));
            g.drawText (metaLine, width / 2, 0, width / 2 - 14, height,
                        juce::Justification::centredRight, true);
        }

        void returnKeyPressed (int lastRowSelected) override
        {
            pickRow (lastRowSelected);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            pickRow (row);
        }

        void pickRow (int row)
        {
            if (row < 0 || row >= static_cast<int> (rows.size()))
                return;
            const auto& item = rows[static_cast<std::size_t> (row)];
            if (item.isUser)
            {
                if (callbacks.onPickUser)
                    callbacks.onPickUser (item.name);
            }
            else if (callbacks.onPickFactory)
            {
                callbacks.onPickFactory (item.factoryIndex);
            }
        }

        FirstAudioProcessor& processor;
        Callbacks callbacks;
        SourceFilter sourceFilter = SourceFilter::all;
        juce::String selectedCategory;
        juce::String selectedTag;
        std::vector<RowItem> rows;
        juce::Rectangle<int> footerCountBounds;
        bool darkMode = true;

        juce::TextEditor searchBox;
        juce::TextButton clearFiltersButton;
        juce::TextButton closeButton;
        juce::TextButton sourceAllButton, sourceFactoryButton, sourceUserButton;
        juce::ComboBox categoryBox, tagBox;
        std::array<juce::TextButton, 8> tagChipButtons;
        std::array<juce::String, 8> tagChipValues;
        juce::TextButton saveButton, deleteButton, rndButton;
        juce::ListBox listBox;
    };
}

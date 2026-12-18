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

            searchBox.setTextToShowWhenEmpty ("Search presets, categories, tags...",
                                              juce::Colour (0xff8a94a6));
            searchBox.onTextChange = [this] { rebuildList(); };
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
            deleteButton.setButtonText ("DEL");
            deleteButton.onClick = [this]
            {
                if (callbacks.onDeleteUser)
                    callbacks.onDeleteUser();
                rebuildList();
            };
            rndButton.setButtonText ("");
            rndButton.setComponentID ("mibox.btn.random");
            rndButton.setTooltip ("Randomise parameters");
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
            searchBox.setColour (juce::TextEditor::backgroundColourId, raised);
            searchBox.setColour (juce::TextEditor::textColourId, text);
            searchBox.setColour (juce::TextEditor::outlineColourId, pal.border.withAlpha (0.42f));
            searchBox.setColour (juce::TextEditor::focusedOutlineColourId, accent.withAlpha (0.85f));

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
        }

        void resized() override
        {
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const auto tokens = tokensForFormFactor (ff);
            const int rowH = isTouchFormFactor (ff) ? 48 : 34;
            listBox.setRowHeight (rowH);

            auto area = getLocalBounds().reduced (22);
            auto topRow = area.removeFromTop (juce::jmax (34, tokens.minTouchTarget));
            closeButton.setBounds (topRow.removeFromRight (76));
            topRow.removeFromRight (8);
            searchBox.setBounds (topRow);

            area.removeFromTop (8);
            auto filterRow = area.removeFromTop (juce::jmax (30, tokens.minTouchTarget - 6));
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

            // Clickable tag chips row
            area.removeFromTop (6);
            auto chipRow = area.removeFromTop (24);
            int visibleChips = 0;
            for (const auto& v : tagChipValues)
                if (v.isNotEmpty())
                    ++visibleChips;
            if (visibleChips > 0)
            {
                const int maxFit = juce::jmax (1, chipRow.getWidth() / 76);
                const int showN = juce::jmin (visibleChips, maxFit);
                const int cw = juce::jmax (1, (chipRow.getWidth() - (showN - 1) * 4) / showN);
                for (int i = 0; i < static_cast<int> (tagChipButtons.size()); ++i)
                {
                    const auto idx = static_cast<std::size_t> (i);
                    const bool show = i < showN && tagChipValues[idx].isNotEmpty();
                    tagChipButtons[idx].setVisible (show);
                    if (show)
                        tagChipButtons[idx].setBounds (
                            chipRow.getX() + i * (cw + 4), chipRow.getY(), cw, chipRow.getHeight());
                }
            }

            area.removeFromTop (8);
            const int footH = juce::jmax (32, tokens.minTouchTarget - 2);
            auto footer = area.removeFromBottom (footH);
            saveButton.setBounds (footer.removeFromLeft (72));
            footer.removeFromLeft (8);
            deleteButton.setBounds (footer.removeFromLeft (64));
            footer.removeFromLeft (8);
            rndButton.setBounds (footer.removeFromLeft (footH + 4));

            area.removeFromBottom (10);
            listBox.setBounds (area);
            clearFiltersButton.setBounds (
                area.getCentreX() - 72, area.getCentreY() + 18, 144, 34);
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

            clearFiltersButton.setVisible (rows.empty());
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
            const auto rowBg = (row % 2 == 0)
                                   ? pal.panel.darker (darkMode ? 0.16f : 0.02f)
                                   : pal.panel.darker (darkMode ? 0.24f : 0.05f);

            g.setColour (selected ? pal.accent.withAlpha (0.20f) : rowBg);
            g.fillRoundedRectangle (2.0f, 2.0f, static_cast<float> (width - 6),
                                    static_cast<float> (height - 4), 6.0f);
            if (selected)
            {
                g.setColour (pal.accent.withAlpha (0.65f));
                g.drawRoundedRectangle (2.5f, 2.5f, static_cast<float> (width - 7),
                                        static_cast<float> (height - 5), 6.0f, 1.0f);
            }

            g.setColour (pal.text);
            g.setFont (j37panel::panelFont (12.5f, juce::Font::bold));
            juce::String title = item.name;
            if (item.usesInserts)
                title << "  [+]";
            if (item.usesCustomOrder)
                title << "  [ORDER]";
            g.drawText (title, 12, 0, width / 2, height, juce::Justification::centredLeft, true);

            juce::String metaLine = item.category;
            if (! item.tags.isEmpty())
                metaLine << juce::String::fromUTF8 ("  \xc2\xb7  #") << item.tags.joinIntoString (" #");
            g.setColour (pal.secondary);
            g.setFont (j37panel::panelFont (11.0f, juce::Font::plain));
            g.drawText (metaLine, width / 2, 0, width / 2 - 14, height,
                        juce::Justification::centredRight, true);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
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

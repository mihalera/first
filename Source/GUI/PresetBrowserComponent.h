// =============================================================================
//  Mix Box V4 Preset Browser Overlay (P8).
//
//  Provides instant text search (name, category, tags), category filter pills,
//  clickable tag filter chips, FACTORY / USER switching, '+' insert badge,
//  teaching empty state with one-click filter reset, and footer workflow keys.
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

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
                rebuildList();
            };
            addAndMakeVisible (tagBox);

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
            rndButton.setButtonText ("RND");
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
            listBox.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff12161c));
            addAndMakeVisible (listBox);

            rebuildList();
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
            g.fillAll (juce::Colour (0xe60d1014));
            auto card = getLocalBounds().reduced (12).toFloat();
            g.setColour (juce::Colour (0xff181d25));
            g.fillRoundedRectangle (card, 10.0f);
            g.setColour (juce::Colour (0xff2e3746));
            g.drawRoundedRectangle (card, 10.0f, 1.0f);

            if (rows.empty())
            {
                g.setColour (juce::Colour (0xff9aa5b5));
                g.setFont (juce::Font (juce::FontOptions (14.0f)));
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

            auto area = getLocalBounds().reduced (24);
            auto topRow = area.removeFromTop (juce::jmax (34, tokens.minTouchTarget));
            closeButton.setBounds (topRow.removeFromRight (76));
            topRow.removeFromRight (8);
            searchBox.setBounds (topRow);

            area.removeFromTop (8);
            auto filterRow = area.removeFromTop (juce::jmax (30, tokens.minTouchTarget - 6));
            sourceAllButton.setBounds (filterRow.removeFromLeft (56));
            filterRow.removeFromLeft (4);
            sourceFactoryButton.setBounds (filterRow.removeFromLeft (78));
            filterRow.removeFromLeft (4);
            sourceUserButton.setBounds (filterRow.removeFromLeft (64));
            filterRow.removeFromLeft (10);
            const int halfW = juce::jmax (90, (filterRow.getWidth() - 8) / 2);
            categoryBox.setBounds (filterRow.removeFromLeft (halfW));
            filterRow.removeFromLeft (8);
            tagBox.setBounds (filterRow);

            area.removeFromTop (8);
            auto footer = area.removeFromBottom (juce::jmax (34, tokens.minTouchTarget));
            saveButton.setBounds (footer.removeFromLeft (72));
            footer.removeFromLeft (8);
            deleteButton.setBounds (footer.removeFromLeft (64));
            footer.removeFromLeft (8);
            rndButton.setBounds (footer.removeFromLeft (64));

            area.removeFromBottom (8);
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
        };

        void clearAllFilters()
        {
            searchBox.setText ({}, juce::dontSendNotification);
            sourceFilter = SourceFilter::all;
            sourceAllButton.setToggleState (true, juce::dontSendNotification);
            selectedCategory.clear();
            selectedTag.clear();
            categoryBox.setSelectedId (1, juce::dontSendNotification);
            tagBox.setSelectedId (1, juce::dontSendNotification);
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
                                      meta.usesInserts });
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
                    rows.push_back ({ true, -1, userName, "User", { "User" }, false });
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
            g.setColour (selected ? juce::Colour (0x3334d399) : juce::Colour (0xff151a22));
            g.fillRoundedRectangle (2.0f, 2.0f, static_cast<float> (width - 4),
                                    static_cast<float> (height - 4), 6.0f);

            g.setColour (juce::Colour (0xffe8eef6));
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            const auto title = item.usesInserts ? (item.name + "  [+]") : item.name;
            g.drawText (title, 12, 0, width / 2, height, juce::Justification::centredLeft, true);

            juce::String metaLine = item.category;
            if (! item.tags.isEmpty())
                metaLine << "  ·  #" << item.tags.joinIntoString (" #");
            g.setColour (juce::Colour (0xff8c99ad));
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (metaLine, width / 2, 0, width / 2 - 12, height,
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

        juce::TextEditor searchBox;
        juce::TextButton clearFiltersButton;
        juce::TextButton closeButton;
        juce::TextButton sourceAllButton, sourceFactoryButton, sourceUserButton;
        juce::ComboBox categoryBox, tagBox;
        juce::TextButton saveButton, deleteButton, rndButton;
        juce::ListBox listBox;
    };
}

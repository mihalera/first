// =============================================================================
//  Mix Box V4 editor paint entry point and shared texture layer builder.
// =============================================================================

#include "PluginEditor.h"

#include "GUI/EditorPreferences.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"

#include <cmath>
#include <utility>

using j37panel::paletteFor;

void FirstAudioProcessorEditor::configureTextureWeights (float drive, float gainReduction)
{
    constexpr float grainWeight = 0.040f;
    constexpr float shimmerBase = 0.015f;
    constexpr float shimmerDrive = 0.030f;
    constexpr float wearWeight = 0.030f;

    const auto doseBoost = darkTheme ? 1.0f : 2.2f;

    panelTextureDrive = juce::jlimit (0.0f, 1.0f, drive);
    panelTextureGainReduction = juce::jlimit (0.0f, 1.0f, gainReduction);

    const auto shimmer = (shimmerBase + shimmerDrive * panelTextureDrive) * doseBoost;
    panelTextureWeights = { grainWeight * doseBoost, shimmer, wearWeight * doseBoost };

    tapeScene.setTextureWeights (grainWeight * doseBoost, shimmer, wearWeight * doseBoost);
}

void FirstAudioProcessorEditor::rebuildPanelTextureLayers()
{
    const auto bounds = getLocalBounds();
    if (bounds.isEmpty())
    {
        panelTextureImage = {};
        return;
    }

    constexpr float grainWeight = 0.040f;
    constexpr float wearWeight = 0.030f;
    const auto doseBoost = darkTheme ? 1.0f : 2.2f;
    const auto grainDose = grainWeight * doseBoost;
    const auto wearDose = wearWeight * doseBoost;

    const auto w = juce::jmax (1, bounds.getWidth() / 2);
    const auto h = juce::jmax (1, bounds.getHeight() / 2);

    const auto& background = j37panel::assets::backgroundChoiceFor (j37panel::assets::activeBackground);
    const auto userPanel = j37panel::liveThemeChoice == j37panel::ThemeChoice::user;
    const auto backgroundIsTheme = background.symbol != nullptr && background.symbol[0] == '\0';

    if (userPanel && background.symbol != nullptr && background.symbol[0] != '\0')
    {
        if (const auto& chosen = j37panel::assets::cachedImage (background.symbol); chosen.isValid())
        {
            panelTextureImage = chosen.rescaled (w, h, juce::Graphics::mediumResamplingQuality);
            return;
        }
    }

    const auto materialIndex = userPanel ? background.materialIndex
                                         : static_cast<int> (j37panel::liveThemeChoice);

    if (backgroundIsTheme || ! userPanel)
    {
        if (const auto& materials = j37panel::assets::cachedImage ("panel_materials_png");
            materials.isValid())
        {
            constexpr int materialCount = static_cast<int> (j37panel::ThemeChoice::user) + 1;
            if (materials.getWidth() % materialCount == 0
                && materialIndex >= 0 && materialIndex < materialCount)
            {
                const auto materialWidth = materials.getWidth() / materialCount;
                const auto material = materials.getClippedImage (
                    juce::Rectangle<int> (materialIndex * materialWidth, 0,
                                          materialWidth, materials.getHeight()));
                if (material.isValid())
                {
                    panelTextureImage = material.rescaled (w, h, juce::Graphics::mediumResamplingQuality);
                    return;
                }
            }
        }

        if (const auto& surface = j37panel::assets::cachedImage ("panel_texture_png");
            surface.isValid())
        {
            panelTextureImage = surface.rescaled (w, h, juce::Graphics::mediumResamplingQuality);
            return;
        }
    }

    auto image = juce::Image (juce::Image::ARGB, w, h, true);
    const auto hashOf = [] (float x)
    {
        return std::fmod (std::abs (std::sin (x) * 43758.5453123f), 1.0f);
    };

    const auto grainInk = paletteFor (darkTheme).text;
    const auto grainEdge = paletteFor (darkTheme).knobEdge;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const auto n = hashOf (static_cast<float> (x * y) * 7.5f
                                   + static_cast<float> (x) * 1.7f
                                   + static_cast<float> (y) * 2.3f);
            const auto bright = n > 0.5f;
            const auto alpha = grainDose * std::abs (n - 0.5f) * 2.0f;
            image.setPixelAt (x, y,
                              (bright ? grainInk : grainEdge)
                                  .withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
        }
    }

    juce::Graphics imageGraphics (image);
    for (int gy = 0; gy < 5; ++gy)
    {
        for (int gx = 0; gx < 9; ++gx)
        {
            const auto fi = static_cast<float> (gy * 9 + gx);
            const auto n = hashOf (fi * 4.19f + 2.17f);
            if (n < 0.55f)
                continue;
            const auto cx = (static_cast<float> (gx) + hashOf (fi * 1.61f)) / 9.0f;
            const auto cy = (static_cast<float> (gy) + hashOf (fi * 2.71f)) / 5.0f;
            const auto size = 30.0f + 40.0f * hashOf (fi * 3.37f);
            const auto alpha = wearDose * (n - 0.5f) * 2.0f;
            imageGraphics.setColour (grainEdge.withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
            imageGraphics.fillEllipse (cx * static_cast<float> (w) - size * 0.5f,
                                       cy * static_cast<float> (h) - size * 0.5f, size, size);
        }
    }

    panelTextureImage = std::move (image);
}

void FirstAudioProcessorEditor::paint (juce::Graphics& g)
{
    paintV4Shell (g);
}

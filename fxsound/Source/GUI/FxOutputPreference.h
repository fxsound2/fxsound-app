/*
FxSound
Copyright (C) 2026  FxSound LLC

Contributors:
    www.theremino.com (2025)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include <JuceHeader.h>
#include "FxController.h"

class FxOutputPreferenceListModel;

class FxOutputDeviceRow : public Component
{
    // Shows its hover image while it has keyboard focus, instead of a focus ring
    class FocusImageButton : public DrawableButton
    {
    public:
        using DrawableButton::DrawableButton;

        std::function<void()> onFocusChange;

    private:
        void focusGained(FocusChangeType cause) override
        {
            DrawableButton::focusGained(cause);
            if (onFocusChange)
                onFocusChange();
        }

        void focusLost(FocusChangeType cause) override
        {
            DrawableButton::focusLost(cause);
            if (onFocusChange)
                onFocusChange();
        }
    };

public:
    explicit FxOutputDeviceRow(FxOutputPreferenceListModel& model);
    void update(int index, bool is_row_selected, const DeviceConfig& device_config);

    // Gives keyboard focus to the Move up (or Move down) button, or the other one when hidden
    void focusMoveButton(bool up);

private:
    static constexpr int BUTTON_WIDTH = 18;
    static constexpr int MARGIN = 5;
    static constexpr int PRESET_LIST_WIDTH = 150;

    void paint(Graphics& g) override;
    void focusOfChildComponentChanged(FocusChangeType cause) override;

    // The list's row element already names the device. Without this, the row component is an extra
    // empty element in the row, which Narrator reads as the row's content (only "row 2 of 5" is heard).
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override
    {
        return createIgnoredAccessibilityHandler(*this);
    }
    void updateAccessibleText();
    void updateButtonImages();
    void moveRow(bool up);
    
    FxOutputPreferenceListModel& output_preference_list_model_;
    
    std::unique_ptr<Drawable> up_image_;
    std::unique_ptr<Drawable> down_image_;
    std::unique_ptr<Drawable> up_selected_image_;
    std::unique_ptr<Drawable> down_selected_image_;
    std::unique_ptr<Drawable> remove_image_;
    std::unique_ptr<Drawable> remove_hover_image_;
    FocusImageButton up_button_;
    FocusImageButton down_button_;
    FocusImageButton remove_button_;
    Label device_name_;
    ComboBox preset_list_;

    int row_index_;
    bool is_row_selected_;
    DeviceConfig device_config_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxOutputDeviceRow)
};

class FxOutputPreferenceListModel : public ListBoxModel, public FxModel::Listener
{
public:
    FxOutputPreferenceListModel();
    ~FxOutputPreferenceListModel();

    int getNumRows() override;

    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;

    String getNameForRow(int rowNumber) override;

    void selectedRowsChanged(int lastRowSelected) override;

    Component* refreshComponentForRow(int rowNumber, bool isRowSelected, Component* existingComponent) override;

    void moveRowUp(int index);

    void moveRowDown(int index);

    void deleteRow(int index);

    void modelChanged(FxModel::Event event) override;

    void updateDeviceConfig(const DeviceConfig device_config);

    std::function<void()> onModelChanged;
    std::function<void(int row_index)> onRowMoved;
    std::function<void(int row_index)> onSelectionChanged;

private:
    void persist();

    juce::Array<DeviceConfig> device_configs_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxOutputPreferenceListModel)
};


class FxOutputPreference : public Component, public KeyListener
{
public:
    FxOutputPreference();

    void update();
    void setListTitle(const String& title);

private:
    static constexpr int ROW_HEIGHT = 40;

    void resized() override;
    void paint(Graphics& g) override;
    bool keyPressed(const KeyPress& key, Component* originatingComponent) override;

    ListBox output_preference_list_;
    FxOutputPreferenceListModel output_preference_model_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxOutputPreference)
};


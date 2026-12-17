/*
FxSound
Copyright (C) 2025  FxSound LLC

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

#include "FxPresetExportDialog.h"
#include "FxAccessibility.h"

FxPresetExportDialog::FxPresetExportDialog() : FxWindow("Export Presets")
{
    setContent(&preset_export_content_);
    setContentFocusFirst(true);

    centreWithSize(getWidth(), getHeight());
    addToDesktop(0);
    toFront(true);
    setAlwaysOnTop(true);
}

bool FxPresetExportDialog::keyPressed(const KeyPress& key)
{
    if (key == KeyPress::escapeKey)
    {
        exitModalState(0);
        removeFromDesktop();
        return true;
    }

    return Component::keyPressed(key);
}

void FxPresetExportDialog::closeButtonPressed()
{
    exitModalState(0);
    removeFromDesktop();
}

FxPresetExportDialog::PresetExportProgress::PresetExportProgress()
{
    setFramesPerSecond(30);
    colour_gradient_start_ = 0.0;
}

void FxPresetExportDialog::PresetExportProgress::update()
{
    colour_gradient_start_ += 0.01f;
}

void FxPresetExportDialog::PresetExportProgress::paint(Graphics& g)
{
    if (colour_gradient_start_ >= 1.0)
    {
        colour_gradient_start_ = 0.0;
    }

    ColourGradient gradient = ColourGradient::horizontal(Colour(FXCOLOR(ImageButton)).withAlpha(1.0f), colour_gradient_start_* (float)getWidth(), Colour(FXCOLOR(VerticalSliderLow)).withAlpha(1.0f), (float)getWidth());

    g.setFillType(FillType(gradient));
    auto area = getLocalBounds().toFloat();
    g.fillRoundedRectangle(area, (float)getHeight() / 2);
}

FxPresetExportDialog::PresetExportComponent::PresetExportComponent() : export_button_(TRANS("Export"))
{
    Desktop::getInstance().addFocusChangeListener(this);

    auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());

    select_presets_label_.setText(TRANS("Select the presets to export..."), NotificationType::dontSendNotification);
    select_presets_label_.setFont(theme.getNormalFont());
    select_presets_label_.setColour(Label::ColourIds::textColourId, getLookAndFeel().findColour(TextButton::textColourOnId));
    select_presets_label_.setJustificationType(Justification::centredLeft);

    preset_list_.setColour(ListBox::ColourIds::backgroundColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
    preset_list_.setColour(ListBox::ColourIds::outlineColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
    preset_list_.setColour(ListBox::ColourIds::textColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
    preset_list_.setRowHeight(TEXT_HEIGHT + 6);
    preset_list_.setModel(this);
    preset_list_.setMultipleSelectionEnabled(true);
    preset_list_.setClickingTogglesRowSelection(true);
    preset_list_.setTitle(select_presets_label_.getText());
    preset_list_.addKeyListener(this);

    export_button_.setMouseCursor(MouseCursor::PointingHandCursor);
    export_button_.setEnabled(false);
    export_button_.setSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    export_button_.addListener(this);

    preset_export_progress_.setSize(WIDTH, 2);
    // Decorative animation: nothing for screen readers to read
    preset_export_progress_.setAccessible(false);

    addAndMakeVisible(select_presets_label_);
    addAndMakeVisible(export_button_);
    addChildComponent(preset_export_progress_);
    addAndMakeVisible(preset_list_);

    setSize(WIDTH, HEIGHT);
}

void FxPresetExportDialog::PresetExportComponent::resized()
{
    auto bounds = getLocalBounds();
    bounds.setTop(10);
    bounds.reduce(20, 0);

    RectanglePlacement placement(RectanglePlacement::xLeft
                                | RectanglePlacement::yTop
                                | RectanglePlacement::doNotResize);
    auto component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), TEXT_HEIGHT);
    select_presets_label_.setBounds(placement.appliedTo(component_area, bounds));

    bounds.setTop(select_presets_label_.getBottom() + 10);

    component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), LIST_HEIGHT);
    preset_list_.setBounds(placement.appliedTo(component_area, bounds));

    bounds.setTop(preset_list_.getBottom() + 10);

    preset_export_progress_.setBounds(0, bounds.getY(), WIDTH, 2);

    bounds.setTop(preset_export_progress_.getBottom() + 10);

    component_area = juce::Rectangle<int>(0, 0, export_button_.getWidth(), export_button_.getHeight());
    placement = RectanglePlacement(RectanglePlacement::xRight
                                  | RectanglePlacement::yTop
                                  | RectanglePlacement::doNotResize);
    export_button_.setBounds(placement.appliedTo(component_area, bounds));
}

int FxPresetExportDialog::PresetExportComponent::getNumRows()
{
    return FxModel::getModel().getPresetCount();
}

void FxPresetExportDialog::PresetExportComponent::paintListBoxItem(int rowNumber, Graphics &g, int width, int height, bool rowIsSelected)
{
    if (rowIsSelected)
    {
        g.fillAll(Colour(FXCOLOR(ImageButton)).withAlpha(1.0f));
    }

    auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());

    auto preset = FxModel::getModel().getPreset(rowNumber);
    auto area = juce::Rectangle<float>(0, 0, static_cast<float>(width), static_cast<float>(height));
    area.reduce(10, 0);
    g.setColour(Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f));
    g.setFont(theme.getNormalFont());
    g.drawText(preset.name, area, Justification::centredLeft, true);

    if (rowNumber == cursor_row_)
    {
        // Keyboard cursor
        const auto& style = FxTheme::getFocusStyle(FxTheme::FocusKind::ListRow);
        g.setColour(FxTheme::getFocusColour(FxTheme::FocusKind::ListRow));
        g.drawRect(juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)), style.thickness);
    }
}

void FxPresetExportDialog::PresetExportComponent::listBoxItemClicked(int row, const MouseEvent&)
{
    // Clicking the preset under the cursor ticks or unticks it without moving the screen reader's focus,
    // so nothing would be read. Clicking another preset moves the focus there, and its state is read.
    auto focus_stays = cursor_row_ == row;

    setCursorRow(row);

    if (focus_stays)
    {
        FxAccessibility::announce(preset_list_.isRowSelected(row) ? TRANS("Selected") : TRANS("Not selected"));
    }
}

FxPresetExportDialog::PresetExportComponent::~PresetExportComponent()
{
    Desktop::getInstance().removeFocusChangeListener(this);
}

void FxPresetExportDialog::PresetExportComponent::globalFocusChanged(Component* focused)
{
    // The list got the focus without a cursor (the dialog opened, or Tab): put the cursor on the first ticked
    // preset, or the first preset, without ticking it, so the user sees and hears where they are
    if (focused == &preset_list_ && cursor_row_ < 0 && getNumRows() > 0)
    {
        auto first_ticked = preset_list_.getSelectedRow(0);
        setCursorRow(first_ticked >= 0 ? first_ticked : 0);
    }
}

void FxPresetExportDialog::PresetExportComponent::setCursorRow(int row)
{
    cursor_row_ = row;
    preset_list_.scrollToEnsureRowIsOnscreen(row);
    preset_list_.repaint();

    // Have screen readers read the preset under the cursor and whether it is selected
    FxAccessibility::focusListRowAsync(preset_list_, row);
}

bool FxPresetExportDialog::PresetExportComponent::keyPressed(const KeyPress& key, Component*)
{
    auto num_rows = getNumRows();
    if (num_rows == 0 || key.getModifiers().isAnyModifierKeyDown())
    {
        // Shift+arrows (range) and Ctrl+A (all) keep the ListBox behaviour, which runs after this
        // listener returns: mark its selection change as coming from the keyboard until then
        keyboard_selection_ = true;
        Component::SafePointer<PresetExportComponent> safe_this(this);
        MessageManager::callAsync([safe_this]() {
            if (safe_this != nullptr)
                safe_this->keyboard_selection_ = false;
        });
        return false;
    }

    if (key.isKeyCode(KeyPress::spaceKey))
    {
        if (cursor_row_ < 0)
        {
            setCursorRow(0);
            return true;
        }

        preset_list_.flipRowSelection(cursor_row_);

        // The focus stays on the preset, so the screen reader does not read the new state by itself
        FxAccessibility::announce(preset_list_.isRowSelected(cursor_row_) ? TRANS("Selected") : TRANS("Not selected"));
        return true;
    }

    auto page = jmax(1, preset_list_.getHeight() / jmax(1, preset_list_.getRowHeight()) - 1);
    auto row = cursor_row_;

    if (key.isKeyCode(KeyPress::upKey))            row = row < 0 ? 0 : row - 1;
    else if (key.isKeyCode(KeyPress::downKey))     row = row + 1;
    else if (key.isKeyCode(KeyPress::pageUpKey))   row = row - page;
    else if (key.isKeyCode(KeyPress::pageDownKey)) row = row + page;
    else if (key.isKeyCode(KeyPress::homeKey))     row = 0;
    else if (key.isKeyCode(KeyPress::endKey))      row = num_rows - 1;
    else return false;

    setCursorRow(jlimit(0, num_rows - 1, row));
    return true;
}

String FxPresetExportDialog::PresetExportComponent::getNameForRow(int row_number)
{
    if (row_number < 0 || row_number >= FxModel::getModel().getPresetCount())
        return {};

    return FxModel::getModel().getPreset(row_number).name;
}

void FxPresetExportDialog::PresetExportComponent::selectedRowsChanged(int last_row_selected)
{
    // Shift+arrows and Ctrl+A move the cursor too. A click moves it in listBoxItemClicked(): unticking
    // passes the first preset still ticked here, not the one clicked. Space toggles in place.
    if (keyboard_selection_ && last_row_selected >= 0)
    {
        setCursorRow(last_row_selected);
    }

    if (preset_list_.getNumSelectedRows() > 0)
    {
        export_button_.setEnabled(true);
    }
    else
    {
        export_button_.setEnabled(false);
    }
}

void FxPresetExportDialog::PresetExportComponent::buttonClicked(Button* button)
{
    if (button == &export_button_)
    {
        export_button_.setEnabled(false);

        auto selected_presets = preset_list_.getSelectedRows();
        auto* parent = Component::getParentComponent();

        auto finish = [this, parent] (bool show_explorer)
        {
            auto closeDialog = [parent] (bool)
            {
                parent->exitModalState(0);
                parent->removeFromDesktop();
            };

            if (show_explorer)
            {
                FxConfirmationMessage::showMessage(TRANS("Presets are exported successfully!"), FxConfirmationMessage::Style::OK, closeDialog);
                File(File::addTrailingSeparator(File::getSpecialLocation(File::SpecialLocationType::userDocumentsDirectory).getFullPathName()) + L"FxSound\\Presets\\Export\\").revealToUser();
            }
            else
            {
                closeDialog(false);
            }
        };

        if (selected_presets.size() > 0)
        {
            preset_export_progress_.setVisible(true);
            // Not toFront(true): the dialog is already in front, and activating it again later takes the
            // focus back from an overwrite question, which the screen reader then does not read
            Component::getParentComponent()->toFront(false);

            Array<FxModel::Preset> presets;

            for (auto i=0; i<selected_presets.size(); i++)
            {
                presets.add(FxModel::getModel().getPreset(selected_presets[i]));
            }

            FxController::getInstance().exportPresets(presets, finish);
        }
        else
        {
            finish(false);
        }
    }
}
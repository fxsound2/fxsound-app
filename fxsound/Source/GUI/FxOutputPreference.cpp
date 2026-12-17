/*
FxSound
Copyright (C) 2026  FxSound LLC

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

#include "FxController.h"
#include "FxOutputPreference.h"
#include "FxAccessibility.h"

FxOutputDeviceRow::FxOutputDeviceRow(FxOutputPreferenceListModel& model) : up_button_("up", DrawableButton::ImageFitted), down_button_("down", DrawableButton::ImageFitted), remove_button_("remove", DrawableButton::ImageFitted), output_preference_list_model_(model)
{
    setInterceptsMouseClicks(false, true);

    up_image_ = Drawable::createFromImageData(FXIMAGE(ArrowUp), FXIMAGESIZE(ArrowUp));
    down_image_ = Drawable::createFromImageData(FXIMAGE(ArrowDown), FXIMAGESIZE(ArrowDown));
    up_selected_image_ = Drawable::createFromImageData(FXIMAGE(ArrowUpSelected), FXIMAGESIZE(ArrowUpSelected));
    down_selected_image_ = Drawable::createFromImageData(FXIMAGE(ArrowDownSelected), FXIMAGESIZE(ArrowDownSelected));
    remove_image_ = Drawable::createFromImageData(FXIMAGE(RemoveButton), FXIMAGESIZE(RemoveButton));
    remove_hover_image_ = Drawable::createFromImageData(FXIMAGE(RemoveButtonHover), FXIMAGESIZE(RemoveButtonHover));

    for (auto* button : { &up_button_, &down_button_, &remove_button_ })
    {
        FxAccessibility::FocusRing::setDrawsOwnFocus(*button);
        button->onFocusChange = [this]() { updateButtonImages(); };
    }

    up_button_.setMouseCursor(MouseCursor::PointingHandCursor);
    up_button_.setSize(BUTTON_WIDTH, BUTTON_WIDTH);
    up_button_.setWantsKeyboardFocus(true);
    up_button_.onClick = [this]() {
        moveRow(true);
        };

    down_button_.setMouseCursor(MouseCursor::PointingHandCursor);
    down_button_.setSize(BUTTON_WIDTH, BUTTON_WIDTH);
    down_button_.setWantsKeyboardFocus(true);
    down_button_.onClick = [this]() {
        moveRow(false);
        };

    remove_button_.setMouseCursor(MouseCursor::PointingHandCursor);
    remove_button_.setSize(BUTTON_WIDTH, BUTTON_WIDTH);
    remove_button_.setWantsKeyboardFocus(true);
    remove_button_.onClick = [this]() {
        output_preference_list_model_.deleteRow(row_index_);
        };

    preset_list_.setColour(ComboBox::ColourIds::backgroundColourId, Colour(FXCOLOR(WidgetBackground)).withAlpha(1.0f));
    preset_list_.setColour(ComboBox::ColourIds::outlineColourId, Colour(FXCOLOR(RowOutline)).withAlpha(1.0f));
    preset_list_.setColour(ComboBox::ColourIds::focusedOutlineColourId, Colour(FXCOLOR(SelectedRowOutline)).withAlpha(1.0f));
    preset_list_.setWantsKeyboardFocus(true);
    preset_list_.setJustificationType(Justification::centredLeft);
    preset_list_.setTextWhenNothingSelected(TRANS("Select preset"));

    preset_list_.onChange = [this]() {
        auto index = preset_list_.getSelectedItemIndex();
        if (index >= 0)
        {
            auto preset = preset_list_.getItemText(index);
            device_config_.preset = preset;
            output_preference_list_model_.updateDeviceConfig(device_config_);
            if (device_config_.device_name == FxController::getInstance().getOutputName())
            {
                FxController::getInstance().setPreset(preset);
            }
        }
    };

    auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());
    device_name_.setInterceptsMouseClicks(false, false);
    device_name_.setFont(theme.getNormalFont().withHeight(14.0f));
    device_name_.setMinimumHorizontalScale(1.0f);

    addAndMakeVisible(up_button_);
    addAndMakeVisible(down_button_);
    addAndMakeVisible(device_name_);
    addAndMakeVisible(preset_list_);
    addChildComponent(remove_button_);

    // Tab through a row in visual order (left to right). Without this the focus order is sorted by
    // Y first, and the taller preset list comes before the buttons.
    up_button_.setExplicitFocusOrder(1);
    down_button_.setExplicitFocusOrder(2);
    preset_list_.setExplicitFocusOrder(3);
    remove_button_.setExplicitFocusOrder(4);

    row_index_ = -1;
    is_row_selected_ = false;
    updateButtonImages();
}

void FxOutputDeviceRow::moveRow(bool up)
{
    // This component stays at the same row index while the device moves to the next or previous row,
    // so keyboard focus has to follow the device to its new row
    auto had_focus = hasKeyboardFocus(true);
    auto new_index = up ? row_index_ - 1 : row_index_ + 1;
    Component::SafePointer<ListBox> list(findParentComponentOfClass<ListBox>());

    if (up)
        output_preference_list_model_.moveRowUp(row_index_);
    else
        output_preference_list_model_.moveRowDown(row_index_);

    if (had_focus && list != nullptr)
    {
        if (auto* row = dynamic_cast<FxOutputDeviceRow*>(list->getComponentForRowNumber(new_index)))
        {
            row->focusMoveButton(up);
        }
    }
}

void FxOutputDeviceRow::focusMoveButton(bool up)
{
    auto& preferred = up ? up_button_ : down_button_;
    auto& other = up ? down_button_ : up_button_;

    if (preferred.isVisible())
        preferred.grabKeyboardFocus();
    else if (other.isVisible())
        other.grabKeyboardFocus();
}

// The arrows show their selected image in the selected row and while hovered or focused. The Remove button
// is filled while hovered or focused.
void FxOutputDeviceRow::updateButtonImages()
{
    auto up = is_row_selected_ || up_button_.hasKeyboardFocus(false) ? up_selected_image_.get() : up_image_.get();
    up_button_.setImages(up, up_selected_image_.get(), up);

    auto down = is_row_selected_ || down_button_.hasKeyboardFocus(false) ? down_selected_image_.get() : down_image_.get();
    down_button_.setImages(down, down_selected_image_.get(), down);

    auto remove = remove_button_.hasKeyboardFocus(false) ? remove_hover_image_.get() : remove_image_.get();
    remove_button_.setImages(remove, remove_hover_image_.get(), remove);
}

void FxOutputDeviceRow::updateAccessibleText()
{
    up_button_.setTitle(TRANS("Move up"));
    down_button_.setTitle(TRANS("Move down"));
    remove_button_.setTitle(TRANS("Remove"));
    preset_list_.setTitle(TRANS("Preset for <device>").replace("<device>", device_config_.device_name));
}

void FxOutputDeviceRow::focusOfChildComponentChanged(FocusChangeType)
{
    // Scroll a partly hidden row into view when Tab moves to one of its controls
    if (row_index_ >= 0 && hasKeyboardFocus(true))
    {
        if (auto* list = findParentComponentOfClass<ListBox>())
        {
            list->scrollToEnsureRowIsOnscreen(row_index_);
        }
    }
}

void FxOutputDeviceRow::update(int index, bool is_row_selected, const DeviceConfig& device_config)
{
    if (index < 0)
        return;

    row_index_ = index;

    device_config_ = device_config;
    updateAccessibleText();

    up_button_.setVisible(row_index_ > 0);
    down_button_.setVisible(row_index_ < output_preference_list_model_.getNumRows() - 1);

    auto bounds = getLocalBounds().reduced(2);

    auto y = (getHeight() - BUTTON_WIDTH) / 2;
    int x;

    if (row_index_ < (output_preference_list_model_.getNumRows() - 1))
    {
        x = MARGIN;
    }
    else
    {
        x = MARGIN + BUTTON_WIDTH / 2;
    }
    up_button_.setBounds(x, y, BUTTON_WIDTH, BUTTON_WIDTH);

    if (row_index_ != 0)
    {
        x = up_button_.getRight();
    }
    else
    {
        x = MARGIN + BUTTON_WIDTH / 2;
    }
    down_button_.setBounds(x, y, BUTTON_WIDTH, BUTTON_WIDTH);

    remove_button_.setBounds((bounds.getWidth() - BUTTON_WIDTH - MARGIN), y, BUTTON_WIDTH, BUTTON_WIDTH);
    remove_button_.setVisible(!FxController::getInstance().isOutputDevicePresent(device_config.device_name));

    x = remove_button_.getX() - PRESET_LIST_WIDTH - MARGIN;

    preset_list_.setBounds(x, bounds.getY(), PRESET_LIST_WIDTH, bounds.getHeight());

    x = MARGIN * 2 + BUTTON_WIDTH * 2;
    int width = preset_list_.getX() - x - MARGIN;
    device_name_.setBounds(x, bounds.getY(), width, bounds.getHeight());

    device_name_.setText(String::formatted("%d. ", row_index_ + 1) +  device_config.device_name, NotificationType::dontSendNotification);
    device_name_.setEnabled(FxController::getInstance().isOutputDeviceConnected(device_config.device_name));

    if (is_row_selected != is_row_selected_)
    {
        is_row_selected_ = is_row_selected;
        updateButtonImages();
        if (is_row_selected_)
        {
            preset_list_.setColour(ComboBox::ColourIds::outlineColourId, Colour(FXCOLOR(SelectedRowOutline)).withAlpha(1.0f));
        }
        else
        {
            preset_list_.setColour(ComboBox::ColourIds::outlineColourId, Colour(FXCOLOR(RowOutline)).withAlpha(0.5f));
        }
        repaint();
    }

    if (preset_list_.getNumItems() == 0)
    {
        auto& model = FxModel::getModel();
        for (auto i = 0; i < model.getPresetCount(); i++)
            preset_list_.addItem(FxModel::getModel().getPreset(i).name, i + 1);
    }

    int selected_id = 0;
    auto& model = FxModel::getModel();
    for (auto i = 0; i < model.getPresetCount(); i++)
    {
        if (FxModel::getModel().getPreset(i).name == device_config.preset)
        {
            selected_id = i + 1;
            break;
        }
    }
    // Always set (even id 0, which clears the selection) since this Component may be
    // a recycled row whose ComboBox still shows a previous row's selected preset.
    preset_list_.setSelectedId(selected_id, NotificationType::dontSendNotification);
}

void FxOutputDeviceRow::paint(Graphics& g)
{
    if (is_row_selected_)
    {
        g.setColour(Colour(FXCOLOR(SelectedRowOutline)).withAlpha(1.0f));
        g.drawLine(static_cast<float>(device_name_.getX()), static_cast<float>(device_name_.getBottom()) - 0.5f,
                   static_cast<float>(device_name_.getRight()), static_cast<float>(device_name_.getBottom()) - 0.5f, 1.0f);
    }
    else
    {
        g.setColour(Colour(FXCOLOR(RowOutline)).withAlpha(1.0f));
        g.drawLine(static_cast<float>(device_name_.getX()), static_cast<float>(device_name_.getBottom()) - 0.5f,
                   static_cast<float>(device_name_.getRight()), static_cast<float>(device_name_.getBottom()) - 0.5f, 0.5f);
    }    
}

FxOutputPreferenceListModel::FxOutputPreferenceListModel()
{
    DeviceConfig::onDeviceConfigsUpdate = [this]() {
        device_configs_ = FxController::getInstance().getDeviceConfigs();
        if (onModelChanged)
            onModelChanged();
    };

    FxModel::getModel().addListener(this);

    device_configs_ = FxController::getInstance().getDeviceConfigs();
}

FxOutputPreferenceListModel::~FxOutputPreferenceListModel()
{
    DeviceConfig::onDeviceConfigsUpdate = nullptr;

    FxModel::getModel().removeListener(this);
}

int FxOutputPreferenceListModel::getNumRows()
{
    return device_configs_.size();
}

void FxOutputPreferenceListModel::paintListBoxItem(int, juce::Graphics&, int, int, bool)
{
}

String FxOutputPreferenceListModel::getNameForRow(int rowNumber)
{
    if (rowNumber < 0 || rowNumber >= device_configs_.size())
        return {};

    const auto& device_config = device_configs_.getReference(rowNumber);
    if (device_config.preset.isEmpty())
        return device_config.device_name;

    return device_config.device_name + ", " + device_config.preset;
}

void FxOutputPreferenceListModel::selectedRowsChanged(int lastRowSelected)
{
    if (onSelectionChanged)
        onSelectionChanged(lastRowSelected);
}

Component* FxOutputPreferenceListModel::refreshComponentForRow(int rowNumber, bool isRowSelected, Component* existingComponent)
{
    // ListBox keeps spare row components past the last row. Leave those empty: a device row with an
    // empty config would add Tab stops that screen readers cannot name.
    if (rowNumber < 0 || rowNumber >= device_configs_.size())
    {
        delete existingComponent;
        return nullptr;
    }

    auto* row = dynamic_cast<FxOutputDeviceRow*>(existingComponent);

    if (row == nullptr)
        row = new FxOutputDeviceRow(*this);

    row->update(rowNumber, isRowSelected, device_configs_[rowNumber]);

    return row;
}

void FxOutputPreferenceListModel::moveRowUp(int index)
{
    if (index <= 0)
        return;

    device_configs_.swap(index, index - 1);
    persist();

    if (onRowMoved)
        onRowMoved(index - 1);
}

void FxOutputPreferenceListModel::moveRowDown(int index)
{
    if (index >= device_configs_.size() - 1)
        return;

    device_configs_.swap(index, index + 1);
    persist();

    if (onRowMoved)
        onRowMoved(index + 1);
}

void FxOutputPreferenceListModel::deleteRow(int index)
{
    if (index < 0 || index >= device_configs_.size())
        return;

    device_configs_.remove(index);
    persist();

    if (onModelChanged)
        onModelChanged();
}

void FxOutputPreferenceListModel::modelChanged(FxModel::Event event)
{
    if (event == FxModel::Event::OutputListUpdated || event == FxModel::Event::PresetListUpdated)
    {
        if (onModelChanged)
            onModelChanged();
    }
}

void FxOutputPreferenceListModel::updateDeviceConfig(const DeviceConfig device_config)
{
    for (auto i = 0; i < device_configs_.size(); i++)
    {
        if (device_configs_[i].device_name == device_config.device_name)
        {
            device_configs_.getReference(i).preset = device_config.preset;
            break;
        }
    }

    persist();
}

void FxOutputPreferenceListModel::persist()
{
    FxController::getInstance().saveDeviceConfigs(device_configs_);
}

FxOutputPreference::FxOutputPreference()
{
    output_preference_model_.onModelChanged = [this]() {
        output_preference_list_.updateContent();
        output_preference_list_.repaintRow(-1);
    };

    output_preference_model_.onRowMoved = [this](int row_index) {
        output_preference_list_.updateContent();
        output_preference_list_.selectRow(row_index);

        // The screen reader reads the device's row as the focus follows it, then its new position,
        // e.g. "position 2 of 5"
        FxAccessibility::announce(TRANS("position <n> of <count>").replace("<n>", String(row_index + 1))
                                                                  .replace("<count>", String(output_preference_model_.getNumRows())),
                                  false);
    };

    output_preference_model_.onSelectionChanged = [this](int row_index) {
        // Have screen readers announce the device selected with the arrow keys
        FxAccessibility::focusListRowAsync(output_preference_list_, row_index);
    };

    output_preference_list_.setModel(&output_preference_model_);
    output_preference_list_.addKeyListener(this);
    output_preference_list_.setTooltip(TRANS("Use Shift+Up or Shift+Down to change the device priority"));

    addAndMakeVisible(output_preference_list_);

    output_preference_list_.setRowHeight(ROW_HEIGHT);
    output_preference_list_.setMultipleSelectionEnabled(false);

    output_preference_list_.repaint();
}

void FxOutputPreference::setListTitle(const String& title)
{
    output_preference_list_.setTitle(title);
}

void FxOutputPreference::update()
{
    output_preference_list_.updateContent();
    output_preference_list_.resized();
    output_preference_list_.repaint();
}

bool FxOutputPreference::keyPressed(const KeyPress& key, Component*)
{
    auto selected_row = output_preference_list_.getSelectedRow();
    if (selected_row < 0)
        return false;

    if (key == KeyPress(KeyPress::upKey, ModifierKeys::shiftModifier, 0))
    {
        output_preference_model_.moveRowUp(selected_row);
        output_preference_list_.grabKeyboardFocus();
        return true;
    }

    if (key == KeyPress(KeyPress::downKey, ModifierKeys::shiftModifier, 0))
    {
        output_preference_model_.moveRowDown(selected_row);
        output_preference_list_.grabKeyboardFocus();
        return true;
    }

    return false;
}

void FxOutputPreference::resized()
{
    output_preference_list_.setBounds(getLocalBounds().reduced(5, 10));
    output_preference_list_.updateContent();
}

void FxOutputPreference::paint(Graphics& g)
{
    g.setFillType(FillType(Colour(FXCOLOR(WidgetBackground)).withAlpha(1.0f)));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 8.0f);
}

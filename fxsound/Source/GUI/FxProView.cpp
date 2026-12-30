/*
FxSound
Copyright (C) 2025  FxSound LLC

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

#include <JuceHeader.h>
#include "FxProView.h"
#include "FxController.h"
#include "FxTheme.h"

//==============================================================================
FxProView::FxProView()
{
	addAndMakeVisible(audio_controls_);
	addAndMakeVisible(equalizer_);
    addChildComponent(visualizer_);
    // Decorative animation: nothing for screen readers to read
    visualizer_.setAccessible(false);

	equalizer_.addMouseListener(this, true);
	audio_controls_.addMouseListener(this, true);

	setOpaque(false);
	setSize(WIDTH, HEIGHT);
}

void FxProView::setTooltipsEnabled(bool enabled)
{
    if (!enabled)
    {
        tool_tip_.reset();
        return;
    }

    if (tool_tip_ != nullptr)
        return;

    tool_tip_ = std::make_unique<TooltipWindow>(this);

    auto& theme = dynamic_cast<LookAndFeel_V4&>(getLookAndFeel());
    tool_tip_->setColour(TooltipWindow::ColourIds::textColourId, theme.getCurrentColourScheme().getUIColour(LookAndFeel_V4::ColourScheme::defaultText));
    tool_tip_->setOpaque(false);
}

void FxProView::startVisualizer()
{
	visualizer_.start();
}

void FxProView::pauseVisualizer()
{
	visualizer_.pause();
}

void FxProView::update()
{
	audio_controls_.update();
	equalizer_.update();

	visualizer_.calcGradient();

    if (FxController::getInstance().isAudioProcessing())
    {
        visualizer_.reset();
    }

	visualizer_.setVisible(true);
	setSize(WIDTH, HEIGHT + 20);
	// -------------------------- Values always visible since version 2.0 (otherwise they do not appear on touch screens)
	equalizer_.showValues(true);
	audio_controls_.showValues(true);
}

void FxProView::setLookAndFeel()
{
	audio_controls_.setLookAndFeel();
}

void FxProView::resized()
{
    auto component_bounds = juce::Rectangle<int>(PRESET_LIST_X, LIST_Y, LIST_WIDTH, LIST_HEIGHT);
    preset_list_.setBounds(component_bounds);

    component_bounds = juce::Rectangle<int>(OUTPUT_LIST_X, LIST_Y, LIST_WIDTH, LIST_HEIGHT);
    endpoint_list_.setBounds(component_bounds);

    auto visualizer_offset = 0;
    if (visualizer_.isVisible())
    {
        visualizer_.setBounds(40, preset_list_.getBottom() + 20, visualizer_.getWidth(), visualizer_.getHeight());
        visualizer_offset = visualizer_.getHeight() + 20;
    }

    auto bounds = getLocalBounds();

	audio_controls_.setBounds(audio_controls_.getBounds().withX(AUDIO_X).withY(AUDIO_Y+visualizer_offset));
	equalizer_.setBounds(equalizer_.getBounds().withX(audio_controls_.getRight() + 16).withY(AUDIO_Y+visualizer_offset));
}

void FxProView::paint(Graphics& g)
{
	auto& theme = dynamic_cast<LookAndFeel_V4&>(getLookAndFeel());

    auto visualizer_offset = 0;
    if (visualizer_.isVisible())
    {
        visualizer_offset = visualizer_.getHeight() + 20;
    }

	g.setFillType(FillType(theme.getCurrentColourScheme().getUIColour(LookAndFeel_V4::ColourScheme::windowBackground)));
	g.fillAll();

	g.setFillType(FillType(Colour(FXCOLOR(PanelBackground)).withAlpha(0.2f)));
	g.fillRoundedRectangle(20.0f, 16.0f, 1000.0f, static_cast<float>(347+visualizer_offset), 8.0f);

    auto enable_controls = FxModel::getModel().getPowerState();

    preset_list_.setEnabled(enable_controls);
    audio_controls_.setEnabled(enable_controls);
    equalizer_.setEnabled(enable_controls);
	visualizer_.setEnabled(enable_controls);
}

void FxProView::comboBoxChanged(ComboBox* combobox)
{
	FxView::comboBoxChanged(combobox);
}

void FxProView::modelChanged(FxModel::Event model_event)
{
	FxView::modelChanged(model_event);

	if (model_event == FxModel::Event::PresetSelected)
	{
		update();
	}
}

void FxProView::mouseEnter(const MouseEvent& mouse_event)
{
	FxView::mouseEnter(mouse_event);
}

void FxProView::mouseExit(const MouseEvent& mouse_event)
{
	FxView::mouseEnter(mouse_event);
}
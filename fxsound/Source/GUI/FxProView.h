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

#pragma once

#include <JuceHeader.h>
#include "FxView.h"
#include "FxAudioControls.h"
#include "FxEqualizer.h"
#include "FxVisualizer.h"

//==============================================================================
/*
*/
class FxProView  : public FxView
{
public:
    FxProView();
    ~FxProView() = default;

	void startVisualizer();
	void pauseVisualizer();

	void update();

	// A TooltipWindow polls the mouse on a timer and with a global mouse listener for as long as it
	// exists: create it only while the view is on screen.
	void setTooltipsEnabled(bool enabled);

    void setLookAndFeel();

private:
	static constexpr int WIDTH = 1040;
	static constexpr int HEIGHT = 491;
	static constexpr int PRESET_LIST_X = 40;
	static constexpr int OUTPUT_LIST_X = 530;
	static constexpr int LIST_Y = 32;
	static constexpr int AUDIO_X = 40;
	static constexpr int AUDIO_Y = 88;
	static constexpr int LIST_WIDTH = 470;
	static constexpr int LIST_HEIGHT = 40;

	void resized() override;
	void paint(Graphics& g) override;
	void comboBoxChanged(ComboBox* combobox) override;
	void modelChanged(FxModel::Event model_event) override;

	void mouseEnter(const MouseEvent& mouse_event) override;
	void mouseExit(const MouseEvent& mouse_event) override;

	FxAudioControls audio_controls_;
	FxEqualizer equalizer_;
    std::unique_ptr<TooltipWindow> tool_tip_;
    FxVisualizer visualizer_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxProView)
};

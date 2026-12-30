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
#include "FxWindow.h"
#include "FxLiteView.h"
#include "FxProView.h"
#include "FxPowerButton.h"
#include "FxAccessibility.h"

//==============================================================================
/*
	This class implements the desktop window that contains an instance of
	our MainComponent class.
*/
class FxMainWindow : public FxWindow, private Button::Listener, public FxModel::Listener
{
public:
    FxMainWindow();
    ~FxMainWindow();

    void show();
    void showLiteView();
    void showProView();
    void update();
    void startVisualizer();
    void pauseVisualizer();

	void setLookAndFeel();
    void setResizeImage();
    void setIcon(bool power, bool processing);
    void enablePowerButton(bool enable);

    bool keyPressed(const KeyPress& key) override;
    void visibilityChanged() override;

private:
    static constexpr int BUTTON_WIDTH = 24;

    void showMenu();
    void buttonClicked(Button* button) override;
    void mouseEnter(const MouseEvent&) override;
    void modelChanged(FxModel::Event model_event) override;
	void userTriedToCloseWindow() override;
	void closeButtonPressed() override;
    void moved() override;
	void lookAndFeelChanged() override;

    // Turns the tooltips, focus-ring mouse tracking and help bubble on only while the window is on
    // screen: each keeps a timer, or a window that gets display-refresh callbacks, running otherwise.
    void updateBackgroundActivity();

    // Makes JUCE look up the monitors again. It repaints a window only on its monitor's refresh, and can
    // miss a monitor connected while FxSound is running, which leaves the window frozen there.
    void refreshDisplays();

	FxLiteView lite_view_;
	FxProView  pro_view_;
    FxPowerButton power_button_;
    DrawableButton menu_button_;
    DrawableButton resize_button_;
    DrawableButton minimize_button_;
    DrawableButton donate_button_;
    BubbleMessageComponent help_bubble_;

    std::unique_ptr<Drawable> menu_image_;
    std::unique_ptr<Drawable> menu_hover_image_;
    std::unique_ptr<Drawable> resize_image_;
    std::unique_ptr<Drawable> resize_hover_image_;
    std::unique_ptr<Drawable> minimize_image_;
    std::unique_ptr<Drawable> minimize_hover_image_;
	std::unique_ptr<Drawable> donate_image_;
	std::unique_ptr<Drawable> donate_hover_image_;

    // The monitor (HMONITOR) the window was last on
    void* monitor_ = nullptr;

    // Last, so it is destroyed while the components it may be drawing next to still exist
    FxAccessibility::FocusRing focus_ring_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxMainWindow)
};

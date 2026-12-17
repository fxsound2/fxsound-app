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

#ifndef FXTHEME_H
#define FXTHEME_H

#include <JuceHeader.h>

//==============================================================================
/*
*/

enum FxThemeMode : int {Dark=0, Light, NumModes};
enum FxColor : int { WindowBackground, WidgetBackground, MenuBackground, Outline, DefaultText, DefaultFill, HighlightedText, HighlightedFill, MenuText,
					 ComboBoxBackground, TextButtonBackground, ImageButton, HintText, ValidTextBorder, InvalidTextBorder, ControlBackground, SliderTrack, SliderHighlight,
					 GraphHigh, GraphLow, EqStart, EqEnd, VerticalSliderLow, MenuHighlightBackground, PanelBackground, RowOutline, SelectedRowOutline, FocusRing, NumColors};
enum FxImage : int { DefaultLogo, HighlightedLogo, IconLogo,
					 PowerOnButton, PowerOffButton, DonateButton, DonateButtonHover, MenuButton, MenuButtonHover,
					 MinimizeButton, MinimizeButtonHover, MaximizeButton, MaximizeButtonHover, MinimizeWindowButton, MinimizeWindowButtonHover,
					 FlipButton, FlipButtonHover, RestoreDefaultsButton, RestoreDefaultsButtonHover, RemoveButton, RemoveButtonHover,
					 ArrowNext, ArrowNextBW, ArrowPrev, ArrowPrevBW, ArrowUpSelected, ArrowUp, ArrowDownSelected, ArrowDown, DropDownArrow, DropDownArrowHover, DropDownArrowGrey,
	                 SliderThumb, SliderThumbBW, NumImages };

class FxTheme : public LookAndFeel_V4
{
public:
    static constexpr int WINDOW_CORNER_RADIUS = 21;
	static constexpr int TITLE_BAR_HEIGHT = 57;
	static constexpr int SLIDER_THUMB_RADIUS = 8;
    static constexpr int ROTARY_SLIDER_THUMB_RADIUS = 5;
    // Keyboard focus indicators: how they look is set in one place, the table in getFocusStyle(). Their colour
    // is FocusRing (the same as SliderHighlight) with the style's alpha.
    enum class FocusKind
    {
        Control,     // ring around a control: text buttons, lists, other controls
        IconButton,  // ring of a fixed square size around an icon button, whatever its size
        SmallIconButton, // as IconButton, smaller: the buttons inside the effects and equalizer panels
        CheckBox,    // ring around a check box's tick box and text
        Link,        // ring around a link's text
        Border,      // a slider's own border in the focus colour, over its highlight
        TextBox,     // an editable text box's own outline while it is focused
        ComboBox,    // a combo box's own border while it is focused
        ListRow,     // outline of the current row in a list with a keyboard cursor (Export Presets)
        HotkeyBox,   // a hotkey box's own border while it is focused (and its corners when it is not)
        SettingsTab, // border on a Settings category button's tile
        Knob         // circle around a rotary knob
    };

    struct FocusStyle
    {
        float margin;         // gap between the control (or its tick box and text, or knob) and the ring
        int size;             // ring: fixed square size for icon buttons smaller than it; 0 follows the control
        float thickness;      // line width
        float alpha;          // colour transparency
        float corner_radius;  // radius of the rounded corners, in pixels
        float corner_ratio;   // radius of the rounded corners as a part of the height; used instead when not 0
    };

    static const FocusStyle& getFocusStyle(FocusKind kind);
    static Colour getFocusColour(FocusKind kind = FocusKind::Border);
	static constexpr int COMBOBOX_BUTTON_SIZE = 18;
	static constexpr int COMBOBOX_BUTTON_MARGIN = 6;

	FxTheme();
	~FxTheme() = default;

	LookAndFeel_V4::ColourScheme getFxColourScheme();

	Label* createComboBoxTextBox(ComboBox& box) override;
	Font getComboBoxFont(ComboBox& box) override;
	void positionComboBoxText(ComboBox& box, Label& label) override;
	void drawComboBox(Graphics& g, int width, int height, bool,
						int, int, int, int, ComboBox& box) override;
	void drawComboBoxTextWhenNothingSelected(Graphics&, ComboBox&, Label&) override;

	void drawLinearSlider(Graphics& g, int x, int y, int width, int height,
							float sliderPos, float minSliderPos, float maxSliderPos,
							const Slider::SliderStyle style, Slider& slider) override;
    void drawRotarySlider(Graphics&, int x, int y, int width, int height,
                            float sliderPosProportional, float rotaryStartAngle,
                            float rotaryEndAngle, Slider&) override;
	int getSliderThumbRadius(Slider& slider) override;
	Slider::SliderLayout getSliderLayout(Slider& slider);

	void drawPopupMenuItem(Graphics& g, const juce::Rectangle<int>& area, bool is_separator, bool is_active,
						   bool is_highlighted, bool is_ticked, bool has_submenu, const String& text,
						   const String& shortcut_key_text, const Drawable* icon, const Colour* text_colour) override;
	Font getPopupMenuFont() override;
	void preparePopupMenuWindow(Component& new_window) override;

	Font getTextButtonFont(TextButton&, int button_height) override;
	void drawButtonBackground(Graphics&, Button&, const Colour& background_colour, bool highlighted, bool down) override;
	void drawTextEditorOutline(Graphics&, int width, int height, TextEditor&) override;

    juce::Rectangle<int> getTooltipBounds(const String& tipText, Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    void drawTooltip(Graphics&, const String& text, int width, int height) override;

	void drawDocumentWindowTitleBar(DocumentWindow& window, Graphics& g, int w, int h, int titleSpaceX, int titleSpaceW,
									   const Image* icon, bool drawTitleTextOnLeft) override;
	Button* createDocumentWindowButton(int buttonType) override;

	void layoutFileBrowserComponent(FileBrowserComponent& browser_component, DirectoryContentsDisplayComponent* file_list_component,
									FilePreviewComponent* preview_component, ComboBox* current_path_box,
									TextEditor* filename_box, Button* go_up_button) override;

    void loadFont(String language);
	Font getNormalFont();
	Font getSmallFont();
	Font getTitleFont();
    Typeface::Ptr getDefaultTypeface();

    // Loads a typeface from a font file in the app's working directory
    // (used for languages that need a font other than the built-in Gilroy),
    // or nullptr if the file doesn't exist.
    Typeface::Ptr loadTypeface(String fileName);

	static FxThemeMode getThemeMode();
	static void setThemeMode(FxThemeMode theme_mode);
	static uint32 getColor(FxColor color);
	static const char* getImage(FxImage image);
	static const int getImageSize(FxImage image);

private:
	void init();

    TextLayout layoutTooltipText(const String& text, Colour colour) noexcept;

	std::unique_ptr<Drawable> drop_down_arrow_;
	std::unique_ptr<Drawable> drop_down_arrow_hover_;
	std::unique_ptr<Drawable> slider_thumb_;
    std::unique_ptr<Drawable> drop_down_arrow_grey_;
    std::unique_ptr<Drawable> slider_thumb_grey_;

	Typeface::Ptr font_400_;
	Typeface::Ptr font_600_;
	Typeface::Ptr font_700_;

	StringArray loaded_typeface_keys_;
	Array<Typeface::Ptr> loaded_typefaces_;

	static const uint32 theme_colors_[FxThemeMode::NumModes][FxColor::NumColors];
	static const char* theme_images_[FxThemeMode::NumModes][FxImage::NumImages];
	static const int theme_image_sizes_[FxThemeMode::NumModes][FxImage::NumImages];
	static FxThemeMode theme_mode_;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxTheme)
};

#define FXCOLOR(color) (FxTheme::getColor(FxColor::color))
#define FXIMAGE(image) (FxTheme::getImage(FxImage::image))
#define FXIMAGESIZE(image) (FxTheme::getImageSize(FxImage::image))

#endif

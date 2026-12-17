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

#include <JuceHeader.h>
#include "FxTheme.h"
#include "FxLanguage.h"
#include "FxComboBox.h"

const uint32 FxTheme::theme_colors_[FxThemeMode::NumModes][FxColor::NumColors] =
{ { 0x181818, 0x181818, 0x383838, 0x2b2b2b, 0xb1b1b1, 0x000000, 0xffffff, 0x0c0c0c, 0xffffff,
	0x000000, 0xd51535, 0xe63462, 0x8a8a8a, 0x009cdd, 0xd51535, 0x0f0f0f, 0xe33250, 0xf7546f,
	0xd51535, 0xfe566a, 0xef4b65, 0x742834, 0xf3f3f3, 0x414141, 0x000000, 0xb1b1b1, 0xe63462, 0xe33250 },

  { 0xf5f5f5, 0xf5f5f5, 0xc7c7c7, 0xfafafa, 0x4e4e4e, 0xffffff, 0x000000, 0xe0e0e0, 0x000000,
	0xd7d7d7, 0x1ac1ff, 0x23b6eb, 0x666666, 0x009cdd, 0xd51535, 0xe0e0e0, 0x0a4d66, 0x53ccff,
	0x1ac1ff, 0x72d8ff, 0x33c8ff, 0x063244, 0x1c1c1c, 0xb9b9b9, 0xc0c0c0, 0x4e4e4e, 0x23b6eb, 0x0a4d66 } };

const char* FxTheme::theme_images_[FxThemeMode::NumModes][FxImage::NumImages] =
{ { BinaryData::logowhite_svg, BinaryData::logored_svg, BinaryData::FxSound_White_Bars_svg,
	BinaryData::power_on_svg, BinaryData::power_off_svg, BinaryData::donate_svg, BinaryData::donate_hover_svg, BinaryData::menu_svg, BinaryData::menu_hover_svg,
	BinaryData::minimize_svg, BinaryData::minimize_hover_svg, BinaryData::maximize_svg, BinaryData::maximize_hover_svg, BinaryData::min_window_svg, BinaryData::min_window_hover_svg,
    BinaryData::flip_white_svg, BinaryData::flip_svg, BinaryData::restore_defaults_white_svg, BinaryData::restore_defaults_svg, BinaryData::remove_svg, BinaryData::remove_hover_svg,
    BinaryData::arrow_next_svg, BinaryData::arrow_next_bw_svg, BinaryData::arrow_prev_svg, BinaryData::arrow_prev_bw_svg, BinaryData::arrow_up_svg, BinaryData::arrow_up_white_svg, BinaryData::arrow_down_svg,  BinaryData::arrow_down_white_svg, BinaryData::dropdown_arrow_white_svg, BinaryData::dropdown_arrow_hover_svg, BinaryData::dropdown_arrow_bw_svg,
	BinaryData::Slider_Thumb_svg, BinaryData::Slider_Thumb_bw_svg },

  { BinaryData::logoblack_svg, BinaryData::logoblue_svg, BinaryData::FxSound_Black_Bars_svg,
	BinaryData::power_on_blue_svg, BinaryData::power_off_black_svg, BinaryData::donate_blue_svg, BinaryData::donate_hover_blue_svg, BinaryData::menu_black_svg, BinaryData::menu_hover_blue_svg,
	BinaryData::minimize_black_svg, BinaryData::minimize_hover_blue_svg, BinaryData::maximize_black_svg, BinaryData::maximize_hover_blue_svg, BinaryData::min_window_black_svg, BinaryData::min_window_hover_blue_svg,
    BinaryData::flip_black_svg, BinaryData::flip_blue_svg, BinaryData::restore_defaults_black_svg, BinaryData::restore_defaults_blue_svg, BinaryData::remove_svg, BinaryData::remove_hover_svg,
	BinaryData::arrow_next_blue_svg, BinaryData::arrow_next_bw_svg, BinaryData::arrow_prev_blue_svg, BinaryData::arrow_prev_bw_svg, BinaryData::arrow_up_blue_svg, BinaryData::arrow_up_black_svg, BinaryData::arrow_down_blue_svg, BinaryData::arrow_down_black_svg, BinaryData::dropdown_arrow_black_svg, BinaryData::dropdown_arrow_hover_blue_svg, BinaryData::dropdown_arrow_bw_svg,
	BinaryData::Slider_Thumb_blue_svg, BinaryData::Slider_Thumb_bw_svg } };

const int FxTheme::theme_image_sizes_[FxThemeMode::NumModes][FxImage::NumImages] =
{ {BinaryData::logowhite_svgSize, BinaryData::logored_svgSize, BinaryData::FxSound_White_Bars_svgSize,
   BinaryData::power_on_svgSize, BinaryData::power_off_svgSize, BinaryData::donate_svgSize, BinaryData::donate_hover_svgSize, BinaryData::menu_svgSize, BinaryData::menu_hover_svgSize,
   BinaryData::minimize_svgSize, BinaryData::minimize_hover_svgSize, BinaryData::maximize_svgSize, BinaryData::maximize_hover_svgSize, BinaryData::min_window_svgSize, BinaryData::min_window_hover_svgSize,
   BinaryData::flip_white_svgSize, BinaryData::flip_svgSize, BinaryData::restore_defaults_white_svgSize, BinaryData::restore_defaults_svgSize, BinaryData::remove_svgSize, BinaryData::remove_hover_svgSize,
   BinaryData::arrow_next_svgSize, BinaryData::arrow_next_bw_svgSize, BinaryData::arrow_prev_svgSize, BinaryData::arrow_prev_bw_svgSize, BinaryData::arrow_up_svgSize, BinaryData::arrow_up_white_svgSize, BinaryData::arrow_down_svgSize,  BinaryData::arrow_down_white_svgSize, BinaryData::dropdown_arrow_white_svgSize, BinaryData::dropdown_arrow_hover_svgSize, BinaryData::dropdown_arrow_bw_svgSize,
   BinaryData::Slider_Thumb_svgSize, BinaryData::Slider_Thumb_bw_svgSize },

  { BinaryData::logoblack_svgSize, BinaryData::logoblue_svgSize, BinaryData::FxSound_Black_Bars_svgSize,
	BinaryData::power_on_blue_svgSize, BinaryData::power_off_black_svgSize, BinaryData::donate_blue_svgSize, BinaryData::donate_hover_blue_svgSize, BinaryData::menu_black_svgSize, BinaryData::menu_hover_blue_svgSize,
	BinaryData::minimize_black_svgSize, BinaryData::minimize_hover_blue_svgSize, BinaryData::maximize_black_svgSize, BinaryData::maximize_hover_blue_svgSize, BinaryData::min_window_black_svgSize, BinaryData::min_window_hover_blue_svgSize,
    BinaryData::flip_black_svgSize, BinaryData::flip_blue_svgSize, BinaryData::restore_defaults_black_svgSize, BinaryData::restore_defaults_blue_svgSize, BinaryData::remove_svgSize, BinaryData::remove_hover_svgSize,
	BinaryData::arrow_next_blue_svgSize, BinaryData::arrow_next_bw_svgSize, BinaryData::arrow_prev_blue_svgSize, BinaryData::arrow_prev_bw_svgSize, BinaryData::arrow_up_blue_svgSize, BinaryData::arrow_up_black_svgSize, BinaryData::arrow_down_blue_svgSize, BinaryData::arrow_down_black_svgSize, BinaryData::dropdown_arrow_black_svgSize, BinaryData::dropdown_arrow_hover_blue_svgSize, BinaryData::dropdown_arrow_bw_svgSize,
	BinaryData::Slider_Thumb_blue_svgSize, BinaryData::Slider_Thumb_bw_svgSize } };

FxThemeMode FxTheme::theme_mode_ = FxThemeMode::Dark;

//==============================================================================
FxTheme::FxTheme() : LookAndFeel_V4()
{
	init();
}

void FxTheme::init()
{
	setColourScheme(getFxColourScheme());

	setColour(ComboBox::ColourIds::arrowColourId, Colour(FXCOLOR(ImageButton)).withAlpha(1.0f));
	setColour(ComboBox::ColourIds::backgroundColourId, Colour(FXCOLOR(ComboBoxBackground)).withAlpha(1.0f));
	setColour(ComboBox::ColourIds::outlineColourId, Colour(FXCOLOR(ComboBoxBackground)).withAlpha(1.0f));
	setColour(ComboBox::ColourIds::focusedOutlineColourId, getFocusColour(FocusKind::ComboBox));
	setColour(ComboBox::ColourIds::textColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
	setColour(TextEditor::ColourIds::backgroundColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
	setColour(TextEditor::ColourIds::outlineColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
	setColour(TextEditor::ColourIds::focusedOutlineColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
	setColour(TextEditor::ColourIds::textColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
	setColour(TextEditor::ColourIds::highlightedTextColourId, Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f));
	setColour(TextButton::ColourIds::buttonColourId, Colour(FXCOLOR(TextButtonBackground)).withAlpha(1.0f));
	setColour(TextButton::ColourIds::buttonOnColourId, Colour(FXCOLOR(TextButtonBackground)).withAlpha(1.0f));
	setColour(TextButton::ColourIds::textColourOffId, Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f));
	setColour(TextButton::ColourIds::textColourOnId, Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f));
	setColour(HyperlinkButton::ColourIds::textColourId, Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f));
	setColour(CaretComponent::ColourIds::caretColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
	setColour(PopupMenu::ColourIds::backgroundColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
	setColour(PopupMenu::ColourIds::highlightedBackgroundColourId, Colour(FXCOLOR(ImageButton)).withAlpha(1.0f));
	setColour(Slider::ColourIds::rotarySliderOutlineColourId, Colour(FXCOLOR(SliderTrack)).withAlpha(0.2f));
	setColour(Slider::ColourIds::rotarySliderFillColourId, Colour(FXCOLOR(SliderTrack)).withAlpha(1.0f));
	setColour(ScrollBar::thumbColourId, Colour(FXCOLOR(SliderTrack)).withAlpha(1.0f));

	font_400_ = Typeface::createSystemTypefaceFor(BinaryData::GilroyRegular_ttf, BinaryData::GilroyRegular_ttfSize);
	font_600_ = Typeface::createSystemTypefaceFor(BinaryData::GilroySemibold_ttf, BinaryData::GilroySemibold_ttfSize);
	font_700_ = Typeface::createSystemTypefaceFor(BinaryData::GilroyBold_ttf, BinaryData::GilroyBold_ttfSize);

	drop_down_arrow_ = Drawable::createFromImageData(FXIMAGE(DropDownArrow), FXIMAGESIZE(DropDownArrow));
    drop_down_arrow_hover_ = Drawable::createFromImageData(FXIMAGE(DropDownArrowHover), FXIMAGESIZE(DropDownArrowHover));
	slider_thumb_ = Drawable::createFromImageData(FXIMAGE(SliderThumb), FXIMAGESIZE(SliderThumb));
	drop_down_arrow_grey_ = Drawable::createFromImageData(FXIMAGE(DropDownArrowGrey), FXIMAGESIZE(DropDownArrowGrey));
	slider_thumb_grey_ = Drawable::createFromImageData(FXIMAGE(SliderThumbBW), FXIMAGESIZE(SliderThumbBW));
}

LookAndFeel_V4::ColourScheme FxTheme::getFxColourScheme()
{
	return { Colour(FXCOLOR(WindowBackground)).withAlpha(1.0f), Colour(FXCOLOR(WidgetBackground)).withAlpha(1.0f), Colour(FXCOLOR(MenuBackground)).withAlpha(1.0f),
			 Colour(FXCOLOR(Outline)).withAlpha(1.0f), Colour(FXCOLOR(DefaultText)).withAlpha(1.0f), Colour(FXCOLOR(DefaultFill)).withAlpha(0.2f),
			 Colour(FXCOLOR(HighlightedText)).withAlpha(1.0f), Colour(FXCOLOR(HighlightedFill)).withAlpha(1.0f), Colour(FXCOLOR(MenuText)).withAlpha(1.0f) };
}

Label* FxTheme::createComboBoxTextBox(ComboBox& box)
{
	auto label = LookAndFeel_V4::createComboBoxTextBox(box);
	label->setMouseCursor(MouseCursor::PointingHandCursor);
	box.setMouseCursor(MouseCursor::PointingHandCursor);
	return label;
}

Font FxTheme::getComboBoxFont(ComboBox& box)
{
#if JUCE_MAJOR_VERSION >= 8
	if (box.getHeight() <= 30)
		return Font(FontOptions(font_600_).withHeight(12.5f));
    else
		return Font(FontOptions(font_600_).withHeight(15.0f));
#else
	if (box.getHeight() <= 30)
		return Font(font_600_).withHeight(14.0f);
	else
		return Font(font_600_).withHeight(17.0f);
#endif
}

void FxTheme::positionComboBoxText(ComboBox& box, Label& label)
{
	label.setMinimumHorizontalScale(1.0);
	LookAndFeel_V4::positionComboBoxText(box, label);
	label.setBounds(label.getBounds().withX(5).withRight(box.getWidth() - 37));

	// Leave room for the optional button drawn left of the drop down arrow
	auto fx_box = dynamic_cast<FxComboBox*>(&box);
	if (fx_box != nullptr && fx_box->getButton() != nullptr)
	{
		label.setBounds(label.getBounds().withRight(box.getWidth() - 37 - COMBOBOX_BUTTON_SIZE - COMBOBOX_BUTTON_MARGIN));
	}
}

void FxTheme::drawComboBox(Graphics& g, int width, int height, bool,
							int, int, int, int, ComboBox& box)
{
	auto cornerSize = (float) height / 5;
	Rectangle<int> boxBounds(0, 0, width, height);

	g.setColour(box.findColour(ComboBox::backgroundColourId));
	g.fillRoundedRectangle(boxBounds.toFloat(), cornerSize);

	if (box.hasKeyboardFocus(true))
	{
		const auto& style = getFocusStyle(FocusKind::ComboBox);
		auto corner = style.corner_ratio > 0.0f ? static_cast<float>(height) * style.corner_ratio : style.corner_radius;
		g.setColour(box.findColour(ComboBox::focusedOutlineColourId));
		g.drawRoundedRectangle(boxBounds.toFloat().reduced(style.thickness), corner, style.thickness);
	}
	else
	{
		g.setColour(box.findColour(ComboBox::outlineColourId));
		g.drawRoundedRectangle(boxBounds.toFloat().reduced(0.5f, 0.5f), cornerSize, 1.0f);
	}
	
	int margin = 32;
	if (width <= 150)
        margin = 24;

	g.setColour(box.findColour(ComboBox::arrowColourId).withAlpha((box.isEnabled() ? 1.0f : 0.2f)));
	if (box.isEnabled())
	{
		if (box.isMouseOver())
			drop_down_arrow_hover_->drawWithin(g, Rectangle<float>(static_cast<float>(width - margin), 0.0f, 12.0f, static_cast<float>(height)), { RectanglePlacement::centred }, 1.0f);
		else
			drop_down_arrow_->drawWithin(g, Rectangle<float>(static_cast<float>(width - margin), 0.0f, 12.0f, static_cast<float>(height)), { RectanglePlacement::centred }, 1.0f);
	}
    else
        drop_down_arrow_grey_->drawWithin(g, Rectangle<float>(static_cast<float>(width - margin), 0.0f, 12.0f, static_cast<float>(height)), { RectanglePlacement::centred }, 1.0f);

	auto fx_box = dynamic_cast<FxComboBox*>(&box);
	if (fx_box != nullptr && fx_box->getButton() != nullptr)
	{
		auto button = fx_box->getButton();
		button->setBounds(width - margin - COMBOBOX_BUTTON_MARGIN - COMBOBOX_BUTTON_SIZE, (height - COMBOBOX_BUTTON_SIZE) / 2, COMBOBOX_BUTTON_SIZE, COMBOBOX_BUTTON_SIZE);
		button->setVisible(!box.isPopupActive());
	}
}

void FxTheme::drawComboBoxTextWhenNothingSelected(Graphics& g, ComboBox& box, Label& label)
{
	g.setColour(findColour(ComboBox::textColourId).withMultipliedAlpha(0.5f));

	auto font = label.getLookAndFeel().getLabelFont(label);

	g.setFont(font);

	auto textArea = getLabelBorderSize(label).subtractedFrom(label.getLocalBounds().withX(10));

	g.drawFittedText(box.getTextWhenNothingSelected(), textArea, label.getJustificationType(),
		jmax(1, (int)((float)textArea.getHeight() / font.getHeight())),
		label.getMinimumHorizontalScale());
}

void FxTheme::drawLinearSlider(Graphics& g, int x, int y, int width, int height,
								float sliderPos, float minSliderPos, float maxSliderPos,
								const Slider::SliderStyle style, Slider& slider)
{
	if (style == Slider::LinearVertical)
	{
		float dash_lengths[] = { 5, 2 };

		auto radius = static_cast<float>(getSliderThumbRadius(slider));

        Colour colour1;
        colour1 = Colour(FXCOLOR(SliderTrack)).withAlpha(0.4f);
        Colour colour2;
        colour2 = Colour(FXCOLOR(VerticalSliderLow)).withAlpha(0.4f);

        if (!slider.isEnabled())
        {
            colour1 = colour1.withSaturation(0.0);
            colour2 = colour2.withSaturation(0.0);
        }

		g.setGradientFill(ColourGradient(colour1, { 0, 0 }, colour2, { 0, (float)height }, false));
		g.drawDashedLine(Line<float>(static_cast<float>(x+width/2), static_cast<float>(y), static_cast<float>(x+width/2), static_cast<float>(y+height)), dash_lengths, _countof(dash_lengths), 1.0f);

        if (slider.isEnabled())
		    slider_thumb_->drawWithin(g, Rectangle<float>(static_cast<float>(x + width / 2) - radius, sliderPos - radius, radius * 2, radius * 2), {RectanglePlacement::centred}, 1.0f);
        else
            slider_thumb_grey_->drawWithin(g, Rectangle<float>(static_cast<float>(x + width / 2) - radius, sliderPos - radius, radius * 2, radius * 2), { RectanglePlacement::centred }, 1.0f);

        if (slider.getThumbBeingDragged() >= 0 || slider.hasKeyboardFocus(true))
        {
            Colour colour = Colour(FXCOLOR(SliderHighlight)).withAlpha(0.1f);
            g.setFillType(colour);
            auto highlight = juce::Rectangle<float>(static_cast<float>(x + (width - SLIDER_THUMB_RADIUS*4) / 2), static_cast<float>(y), static_cast<float>(SLIDER_THUMB_RADIUS * 4), static_cast<float>(height)).expanded(0, SLIDER_THUMB_RADIUS);
            g.fillRoundedRectangle(highlight, 20);

            if (slider.hasKeyboardFocus(true))
            {
                g.setColour(getFocusColour());
                // The highlight reaches past the slider's ends, where it is clipped: keep the border inside
                auto border = highlight.getIntersection(slider.getLocalBounds().toFloat().reduced(getFocusStyle(FocusKind::Border).thickness / 2));
                g.drawRoundedRectangle(border, jmin(20.0f, border.getWidth() / 2), getFocusStyle(FocusKind::Border).thickness);
            }
        }
	}
	else if (style == Slider::LinearHorizontal)
	{
		auto radius = static_cast<float>(getSliderThumbRadius(slider));

        Colour colour = Colour(FXCOLOR(SliderTrack)).withAlpha(0.2f);
        if (!slider.isEnabled())
        {
            colour = colour.withSaturation(0.0);
        }

		g.setFillType(colour);
		g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(y+(height-3)/2), static_cast<float>(width), 3.0f, 5.6f);

        colour = Colour(FXCOLOR(SliderTrack)).withAlpha(1.0f);
        if (!slider.isEnabled())
        {
            colour = colour.withSaturation(0.0);
        }

		g.setFillType(colour);
		g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(y+(height-3)/2), sliderPos, 3.0f, 5.6f);

        if (slider.isEnabled())
		    slider_thumb_->drawWithin(g, Rectangle<float>(sliderPos - radius, static_cast<float>(y + height / 2) - radius, radius * 2.0f, radius * 2.0f), { RectanglePlacement::centred }, 1.0f);
        else
            slider_thumb_grey_->drawWithin(g, Rectangle<float>(sliderPos - radius, static_cast<float>(y + height / 2) - radius, radius * 2.0f, radius * 2.0f), { RectanglePlacement::centred }, 1.0f);
	
		if (slider.hasKeyboardFocus(true))
		{
			Colour fill_colour = Colour(FXCOLOR(SliderHighlight)).withAlpha(0.1f);
			g.setFillType(fill_colour);
			auto highlight = juce::Rectangle<int>(x, y, width, height).expanded(SLIDER_THUMB_RADIUS/2, SLIDER_THUMB_RADIUS/2).toFloat();
			g.fillRoundedRectangle(highlight, static_cast<float>(height + SLIDER_THUMB_RADIUS));

			g.setColour(getFocusColour());
			// The highlight reaches past the slider's top and bottom, where it is clipped: keep the border inside
			auto border = highlight.getIntersection(slider.getLocalBounds().toFloat().reduced(getFocusStyle(FocusKind::Border).thickness / 2));
			g.drawRoundedRectangle(border, border.getHeight() / 2, getFocusStyle(FocusKind::Border).thickness);
		}
	}
	else
	{
		LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
	}
}

void FxTheme::drawRotarySlider(Graphics& g, int x, int y, int width, int height, float sliderPos,
                                const float rotaryStartAngle, const float rotaryEndAngle, Slider& slider)
{
    auto outline = slider.findColour(Slider::rotarySliderOutlineColourId);
    auto fill = slider.findColour(Slider::rotarySliderFillColourId);

    if (!slider.isEnabled())
    {
        outline = outline.withSaturation(0.0);
        fill = fill.withSaturation(0.0);
    }

    auto bounds = Rectangle<int>(x, y, width, height).toFloat().reduced(2);

    auto radius = jmin(bounds.getWidth(), bounds.getHeight()) / 2.0f;
    auto toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    auto lineW = 5.0f;
    auto arcRadius = radius - lineW * 0.5f;

    Path backgroundArc;
    backgroundArc.addCentredArc(bounds.getCentreX(),
        bounds.getCentreY(),
        arcRadius,
        arcRadius,
        0.0f,
        rotaryStartAngle,
        rotaryEndAngle,
        true);

    g.setColour(outline);
    g.strokePath(backgroundArc, PathStrokeType(lineW, PathStrokeType::curved, PathStrokeType::rounded));

    Path valueArc;
    valueArc.addCentredArc(bounds.getCentreX(),
        bounds.getCentreY(),
        arcRadius,
        arcRadius,
        0.0f,
        rotaryStartAngle,
        toAngle,
        true);

    g.setColour(fill);
    g.strokePath(valueArc, PathStrokeType(lineW, PathStrokeType::curved, PathStrokeType::rounded));
	if (slider.hasKeyboardFocus(true))
	{
		DropShadow shadow;
		shadow.colour = Colour(FXCOLOR(SliderHighlight)).withAlpha(0.1f);
		shadow.drawForPath(g, backgroundArc);

		const auto& knob = getFocusStyle(FocusKind::Knob);
		g.setColour(getFocusColour(FocusKind::Knob));
		g.drawEllipse(bounds.expanded(knob.margin), knob.thickness);
	}

    auto thumbRadius = getSliderThumbRadius(slider);
    Point<float> thumbPoint(bounds.getCentreX() + arcRadius * std::cos(toAngle - MathConstants<float>::halfPi),
                            bounds.getCentreY() + arcRadius * std::sin(toAngle - MathConstants<float>::halfPi));
    auto thumbX = thumbPoint.getX() - thumbRadius;
    auto thumbY = thumbPoint.getY() - thumbRadius;

    if (slider.isEnabled())
        slider_thumb_->drawWithin(g, Rectangle<float>(thumbX, thumbY, static_cast<float>(thumbRadius * 2), static_cast<float>(thumbRadius * 2)), { RectanglePlacement::centred }, 1.0f);
    else
        slider_thumb_grey_->drawWithin(g, Rectangle<float>(thumbX, thumbY, static_cast<float>(thumbRadius * 2), static_cast<float>(thumbRadius * 2)), { RectanglePlacement::centred }, 1.0f);
}

int FxTheme::getSliderThumbRadius(Slider& slider)
{
    if (slider.getSliderStyle() == Slider::Rotary)
    {
        return ROTARY_SLIDER_THUMB_RADIUS;
    }
    else
    {
        return SLIDER_THUMB_RADIUS;
    }
}

Slider::SliderLayout FxTheme::getSliderLayout(Slider& slider)
{
	auto layout = LookAndFeel_V4::getSliderLayout(slider);
	auto style = slider.getSliderStyle();

	if (style == Slider::LinearVertical)
	{
		auto y = layout.sliderBounds.getY() + (SLIDER_THUMB_RADIUS*2);
		auto height = layout.sliderBounds.getHeight() - (SLIDER_THUMB_RADIUS*2);
		layout.sliderBounds.setY(y);
		layout.sliderBounds.setHeight(height);
	}
	else if (style == Slider::LinearHorizontal)
	{
		auto width = layout.sliderBounds.getWidth() - (SLIDER_THUMB_RADIUS*4);
		layout.sliderBounds.setWidth(width);
	}

	return layout;
}

void FxTheme::drawPopupMenuItem(Graphics& g, const juce::Rectangle<int>& area, bool is_separator, bool is_active,
								bool is_highlighted, bool is_ticked, bool has_submenu, const String& text,
								const String& shortcut_key_text, const Drawable* icon, const Colour* text_colour)
{
	LookAndFeel_V4::drawPopupMenuItem(g, area, is_separator, is_active, is_highlighted||is_ticked, is_ticked,
										has_submenu, text, shortcut_key_text, icon, text_colour);
	
	if (is_ticked)
	{
		g.setColour(findColour(PopupMenu::textColourId).withAlpha(1.0f));
		g.drawRect(area.toFloat());
	}
}

Font FxTheme::getPopupMenuFont()
{
#if JUCE_MAJOR_VERSION >= 8
	return Font(FontOptions(font_600_).withHeight(15.0f));
#else
	return Font(font_600_).withHeight(17.0f);
#endif
}

void FxTheme::preparePopupMenuWindow(Component& new_window)
{
	new_window.setMouseCursor(MouseCursor::PointingHandCursor);
	auto children = new_window.getChildren();
	for (auto child : children)
	{
		child->setMouseCursor(MouseCursor::PointingHandCursor);
	}
}

void FxTheme::loadFont(String language)
{
    auto& language_info = FxLanguage::find(language);

    font_400_ = language_info.font_400_file != nullptr
        ? loadTypeface(language_info.font_400_file)
        : Typeface::createSystemTypefaceFor(BinaryData::GilroyRegular_ttf, BinaryData::GilroyRegular_ttfSize);

    font_600_ = language_info.font_600_file != nullptr
        ? loadTypeface(language_info.font_600_file)
        : Typeface::createSystemTypefaceFor(BinaryData::GilroySemibold_ttf, BinaryData::GilroySemibold_ttfSize);

    font_700_ = language_info.font_700_file != nullptr
        ? loadTypeface(language_info.font_700_file)
        : Typeface::createSystemTypefaceFor(BinaryData::GilroyBold_ttf, BinaryData::GilroyBold_ttfSize);

    if (font_400_ == nullptr)
    {
        font_400_ = Typeface::createSystemTypefaceFor(BinaryData::GilroyRegular_ttf, BinaryData::GilroyRegular_ttfSize);
    }
    if (font_600_ == nullptr)
    {
        font_600_ = Typeface::createSystemTypefaceFor(BinaryData::GilroySemibold_ttf, BinaryData::GilroySemibold_ttfSize);
    }
    if (font_700_ == nullptr)
    {
        font_700_ = Typeface::createSystemTypefaceFor(BinaryData::GilroyBold_ttf, BinaryData::GilroyBold_ttfSize);
    }

    setDefaultSansSerifTypeface(font_600_);
}

Font FxTheme::getTextButtonFont(TextButton&, int button_height)
{
#if JUCE_MAJOR_VERSION >= 8
	return Font(FontOptions(font_600_).withHeight(jmin(14.0f, (float)button_height)));
#else
	return Font(font_600_.get()).withHeight(jmin(17.0f, (float)button_height));
#endif
}

Font FxTheme::getNormalFont()
{
#if JUCE_MAJOR_VERSION >= 8
	return Font(FontOptions(font_600_).withHeight(15.0f));
#else
	return Font(font_600_).withHeight(17.0f);
#endif
}

Font FxTheme::getSmallFont()
{
#if JUCE_MAJOR_VERSION >= 8
	return Font(FontOptions(font_400_).withHeight(14.0f));
#else
	return Font(font_400_).withHeight(14.0f);
#endif
}

Font FxTheme::getTitleFont()
{
#if JUCE_MAJOR_VERSION >= 8
	return Font(FontOptions(font_700_).withHeight(17.0f));
#else
	return Font(font_700_).withHeight(17.0f);
#endif
}

Typeface::Ptr FxTheme::getDefaultTypeface()
{
    return font_400_;
}

FxThemeMode FxTheme::getThemeMode()
{
	return theme_mode_;
}

void FxTheme::setThemeMode(FxThemeMode theme_mode)
{
	auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());

	theme_mode_ = theme_mode;

	theme.init();
}

uint32 FxTheme::getColor(FxColor color)
{
	return theme_colors_[theme_mode_][color];
}

const char* FxTheme::getImage(FxImage image)
{
	return theme_images_[theme_mode_][image];
}

const int FxTheme::getImageSize(FxImage image)
{
	return theme_image_sizes_[theme_mode_][image];
}

Rectangle<int> FxTheme::getTooltipBounds(const String& tipText, Point<int> screenPos, Rectangle<int> parentArea)
{
    const TextLayout tl(layoutTooltipText(tipText, Colours::black));

    auto w = (int)(tl.getWidth() + 20.0f);
    auto h = (int)(tl.getHeight() + 12.0f);

    return Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 18) : screenPos.x + 36,
        screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 12) : screenPos.y + 12,
        w, h)
        .constrainedWithin(parentArea);
}

void FxTheme::drawTooltip(Graphics& g, const String& text, int width, int height)
{
    Rectangle<int> bounds(width, height);
    auto cornerSize = 5.0f;

    g.setColour(findColour(TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle(bounds.toFloat(), cornerSize);

    g.setColour(findColour(TooltipWindow::outlineColourId));
    g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f, 0.5f), cornerSize, 1.0f);

    layoutTooltipText(text, findColour(TooltipWindow::textColourId))
        .draw(g, bounds.toFloat().reduced(10, 0));
}

void FxTheme::drawDocumentWindowTitleBar(DocumentWindow& window, Graphics& g,
										int w, int h, int titleSpaceX, int titleSpaceW,
										const Image* icon, bool drawTitleTextOnLeft)
{
	if (w * h == 0)
		return;

	auto isActive = window.isActiveWindow();

	g.setColour(getCurrentColourScheme().getUIColour(ColourScheme::widgetBackground));
	g.fillAll();

#if JUCE_MAJOR_VERSION >= 8
	Font font(FontOptions{}.withHeight(12.0f).withStyle("plain"));
	g.setFont(font);

	auto textW = static_cast<int>(GlyphArrangement::getStringWidth(font, window.getName()));
#else
	Font font(12.0f, Font::plain);
	g.setFont(font);

	auto textW = font.getStringWidth(window.getName());
#endif
	auto iconW = 0;
	auto iconH = 0;

	if (icon != nullptr)
	{
		iconH = static_cast<int> (font.getHeight());
		iconW = icon->getWidth() * iconH / icon->getHeight() + 4;
	}

	textW = jmin(titleSpaceW, textW + iconW);
	auto textX = drawTitleTextOnLeft ? titleSpaceX
		: jmax(titleSpaceX, (w - textW) / 2);

	if (textX + textW > titleSpaceX + titleSpaceW)
		textX = titleSpaceX + titleSpaceW - textW;

	if (icon != nullptr)
	{
		g.setOpacity(isActive ? 1.0f : 0.6f);
		g.drawImageWithin(*icon, textX, (h - iconH) / 2, iconW, iconH,
			RectanglePlacement::centred, false);
		textX += iconW;
		textW -= iconW;
	}

	if (window.isColourSpecified(DocumentWindow::textColourId) || isColourSpecified(DocumentWindow::textColourId))
		g.setColour(window.findColour(DocumentWindow::textColourId));
	else
		g.setColour(getCurrentColourScheme().getUIColour(ColourScheme::defaultText));

	g.drawText(window.getName(), textX, 0, textW, h, Justification::centredLeft, true);
}

class FxTheme_DocumentWindowButton : public Button
{
public:
	FxTheme_DocumentWindowButton(const String& name, Colour c, const Path& normal, const Path& toggled)
		: Button(name), colour(c), normalShape(normal), toggledShape(toggled)
	{
	}

	void paintButton(Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
	{
		auto background = Colours::grey;

		if (auto* rw = findParentComponentOfClass<ResizableWindow>())
			if (auto lf = dynamic_cast<LookAndFeel_V4*> (&rw->getLookAndFeel()))
				background = lf->getCurrentColourScheme().getUIColour(LookAndFeel_V4::ColourScheme::widgetBackground);

		g.fillAll(background);

		g.setColour((!isEnabled() || shouldDrawButtonAsDown) ? colour.withAlpha(0.6f)
			: colour);

		if (shouldDrawButtonAsHighlighted)
		{
			g.fillAll();
			g.setColour(background);
		}

		auto& p = getToggleState() ? toggledShape : normalShape;

		auto reducedRect = Justification(Justification::centred)
			.appliedToRectangle(Rectangle<int>(12, 12), getLocalBounds())
			.toFloat();

		g.fillPath(p, p.getTransformToScaleToFit(reducedRect, true));
	}

private:
	Colour colour;
	Path normalShape, toggledShape;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxTheme_DocumentWindowButton)
};

void FxTheme::layoutFileBrowserComponent(FileBrowserComponent& browser_component, DirectoryContentsDisplayComponent* file_list_component,
										 FilePreviewComponent* preview_component, ComboBox* current_path_box,
										 TextEditor* filename_box, Button* go_up_button)
{
	LookAndFeel_V4::layoutFileBrowserComponent(browser_component, file_list_component, preview_component, current_path_box, filename_box, go_up_button);

	// JUCE leaves these controls without accessible names (the go up button reads as "up"),
	// so name them for screen readers. This is called on every layout, which also picks up language changes.
	if (auto* list = dynamic_cast<Component*>(file_list_component))
	{
		// Use the browser's title (the dialog's instruction, e.g. "Select the folder...") when it has one
		list->setTitle(browser_component.getTitle().isNotEmpty() ? browser_component.getTitle() : TRANS("Folders"));
	}
	if (current_path_box != nullptr)
	{
		current_path_box->setTitle(TRANS("Current folder"));
	}
	// Only name the folder box when the owner has not: the Import dialog adds the folder name to it
	if (filename_box != nullptr && filename_box->getTitle().isEmpty())
	{
		filename_box->setTitle(TRANS("Folder"));
	}
	if (go_up_button != nullptr)
	{
		go_up_button->setTitle(TRANS("Go to parent folder"));
	}

	// The folder box's label ("Folder:") is attached to its left and gets at most the 50 pixels JUCE leaves
	// there, which cuts off the label in this font, and longer translations. Move the box right to fit it.
	auto* list_component = dynamic_cast<Component*>(file_list_component);
	if (filename_box != nullptr && list_component != nullptr)
	{
		auto left = list_component->getX();
		for (auto* child : browser_component.getChildren())
		{
			auto* label = dynamic_cast<Label*>(child);
			if (label == nullptr || label->getAttachedComponent() != filename_box)
				continue;

#if JUCE_MAJOR_VERSION >= 8
			auto text_width = static_cast<int>(std::ceil(GlyphArrangement::getStringWidth(label->getFont(), label->getText())));
#else
			auto text_width = label->getFont().getStringWidth(label->getText());
#endif
			auto box_x = left + text_width + label->getBorderSize().getLeftAndRight() + 4;
			if (box_x > filename_box->getX())
				filename_box->setBounds(filename_box->getBounds().withLeft(box_x));
		}
	}

	// The current folder box is editable, so Tab stops on its text and its arrow is not a separate stop.
	// As in Windows, F4 or Alt+Down opens its list.
	if (current_path_box != nullptr && !current_path_box->getProperties()["FxOpenListKeys"])
	{
		struct OpenListKeys : public KeyListener
		{
			bool keyPressed(const KeyPress& key, Component* component) override
			{
				auto* box = dynamic_cast<ComboBox*>(component);
				if (box == nullptr)
					return false;
				if (key.isKeyCode(KeyPress::F4Key) || (key.isKeyCode(KeyPress::downKey) && key.getModifiers().isAltDown()))
				{
					box->showPopup();
					return true;
				}
				return false;
			}
		};
		static OpenListKeys open_list_keys;
		current_path_box->addKeyListener(&open_list_keys);
		current_path_box->getProperties().set("FxOpenListKeys", true);
	}
}

Button* FxTheme::createDocumentWindowButton(int buttonType)
{
	Path shape;
	auto crossThickness = 0.15f;

	if (buttonType == DocumentWindow::closeButton)
	{
		shape.addLineSegment({ 0.0f, 0.0f, 1.0f, 1.0f }, crossThickness);
		shape.addLineSegment({ 1.0f, 0.0f, 0.0f, 1.0f }, crossThickness);

		return new FxTheme_DocumentWindowButton("close", Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f), shape, shape);
	}

	if (buttonType == DocumentWindow::minimiseButton)
	{
		shape.addLineSegment({ 0.0f, 0.5f, 1.0f, 0.5f }, crossThickness);

		return new FxTheme_DocumentWindowButton("minimise", Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f), shape, shape);
	}

	if (buttonType == DocumentWindow::maximiseButton)
	{
		shape.addLineSegment({ 0.5f, 0.0f, 0.5f, 1.0f }, crossThickness);
		shape.addLineSegment({ 0.0f, 0.5f, 1.0f, 0.5f }, crossThickness);

		Path fullscreenShape;
		fullscreenShape.startNewSubPath(45.0f, 100.0f);
		fullscreenShape.lineTo(0.0f, 100.0f);
		fullscreenShape.lineTo(0.0f, 0.0f);
		fullscreenShape.lineTo(100.0f, 0.0f);
		fullscreenShape.lineTo(100.0f, 45.0f);
		fullscreenShape.addRectangle(45.0f, 45.0f, 100.0f, 100.0f);
		PathStrokeType(30.0f).createStrokedPath(fullscreenShape, fullscreenShape);

		return new FxTheme_DocumentWindowButton("maximise", Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f), shape, fullscreenShape);
	}

	jassertfalse;
	return nullptr;
}

TextLayout FxTheme::layoutTooltipText(const String& text, Colour colour) noexcept
{
    const float tooltipFontSize = 14.0f;
    const int maxToolTipWidth = 400;

    AttributedString s;
    s.setWordWrap(AttributedString::WordWrap::byWord);
    s.setJustification(Justification::centredLeft);
    s.append(text, getSmallFont().withHeight(tooltipFontSize), colour);

    TextLayout tl;
    tl.createLayout(s, (float)maxToolTipWidth);
    return tl;
}

Typeface::Ptr FxTheme::loadTypeface(String fileName)
{
    int cached_index = loaded_typeface_keys_.indexOf(fileName);
    if (cached_index >= 0)
    {
        return loaded_typefaces_[cached_index];
    }

    Typeface::Ptr typeface;
    MemoryBlock fontBuffer;
    String filePath = File::addTrailingSeparator(File::getCurrentWorkingDirectory().getFullPathName());
    File fontFile = File(filePath+fileName);
    if (fontFile.exists())
    {
        if (fontFile.loadFileAsData(fontBuffer))
        {
            typeface = Typeface::createSystemTypefaceFor(fontBuffer.getData(), fontBuffer.getSize());
        }
    }

    if (typeface != nullptr)
    {
        loaded_typeface_keys_.add(fileName);
        loaded_typefaces_.add(typeface);
    }
    return typeface;
}

const FxTheme::FocusStyle& FxTheme::getFocusStyle(FocusKind kind)
{
    // One row per FocusKind, in its order
    static const FocusStyle styles[] =
    {
        // Border and Knob take their shape from the slider: Border's corners follow its highlight. TextBox draws a
        // square outline (no corners). ComboBox's and SettingsTab's corner ratios match the rounded corners of the
        // combo box's background (drawComboBox) and the tile (FxSettingsDialog).
        //                   margin  size  thickness  alpha  corner_radius  corner_ratio
        /* Control     */  { 3.0f,   0,    1.0f,      1.0f,  6.0f,          0.0f  },
        /* IconButton  */  { 0.0f,   36,   1.0f,      0.5f,  6.0f,          0.0f  },
        /* SmallIcon   */  { 0.0f,   28,   1.0f,      0.5f,  6.0f,          0.0f  },
        /* CheckBox    */  { 5.0f,   0,    1.0f,      1.0f,  6.0f,          0.0f  },
        /* Link        */  { 4.0f,   0,    1.0f,      1.0f,  6.0f,          0.0f  },
        /* Border      */  { 0.0f,   0,    1.0f,      0.5f,  0.0f,          0.0f  },
        /* TextBox     */  { 0.0f,   0,    1.0f,      1.0f,  0.0f,          0.0f  },
        /* ComboBox    */  { 0.0f,   0,    1.0f,      1.0f,  0.0f,          0.2f  },
        /* ListRow     */  { 0.0f,   0,    1.0f,      1.0f,  0.0f,          0.0f  },
        /* HotkeyBox   */  { 0.0f,   0,    2.0f,      1.0f,  5.0f,          0.0f  },
        /* SettingsTab */  { 2.0f,   0,    2.0f,      1.0f,  0.0f,          0.25f },
        /* Knob        */  { 1.5f,   0,    1.0f,      0.5f,  0.0f,          0.0f  },
    };
    return styles[static_cast<int>(kind)];
}

Colour FxTheme::getFocusColour(FocusKind kind)
{
	return Colour(FXCOLOR(FocusRing)).withAlpha(getFocusStyle(kind).alpha);
}

void FxTheme::drawButtonBackground(Graphics& g, Button& button, const Colour& background_colour, bool highlighted, bool down)
{
    // LookAndFeel_V4 makes a focused button more saturated (x1.3 instead of x0.9). The focus ring shows the
    // focus: keep the button's own colour
    auto colour = button.hasKeyboardFocus(true) ? background_colour.withMultipliedSaturation(0.9f / 1.3f) : background_colour;
    LookAndFeel_V4::drawButtonBackground(g, button, colour, highlighted, down);
}

void FxTheme::drawTextEditorOutline(Graphics& g, int width, int height, TextEditor& editor)
{
    // A combo box draws its own focus outline around its text box
    if (editor.findParentComponentOfClass<ComboBox>() != nullptr)
        return;

    // Focused: the outline in the focus colour, on the text box's edge (like a combo box), instead of a ring
    // around it
    if (editor.isEnabled() && editor.hasKeyboardFocus(true) && !editor.isReadOnly())
    {
        auto thickness = getFocusStyle(FocusKind::TextBox).thickness;
        g.setColour(getFocusColour(FocusKind::TextBox));
        g.drawRect(juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)), thickness);
        return;
    }

    LookAndFeel_V4::drawTextEditorOutline(g, width, height, editor);
}

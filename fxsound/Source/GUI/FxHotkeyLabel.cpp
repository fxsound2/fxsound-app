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
#include "FxHotkeyLabel.h"
#include "FxController.h"
#include "FxTheme.h"
#include "FxAccessibility.h"

namespace
{
	// Exposes the hotkey editor as an edit field named after its hotkey, whose read-only value is the
	// current key combination. Label's own handler would use the key text as the name.
	class FxHotkeyEditorAccessibilityHandler : public AccessibilityHandler
	{
	public:
		explicit FxHotkeyEditorAccessibilityHandler(Label& editor)
			: AccessibilityHandler(editor, AccessibilityRole::editableText, AccessibilityActions(),
								   AccessibilityHandler::Interfaces(std::make_unique<ValueInterface>(editor))),
			  editor_(editor)
		{
		}

		String getHelp() const override { return editor_.getTooltip(); }

	private:
		class ValueInterface : public AccessibilityTextValueInterface
		{
		public:
			explicit ValueInterface(Label& editor) : editor_(editor) {}

			bool isReadOnly() const override { return true; }
			String getCurrentValueAsString() const override { return editor_.getText().trim(); }
			void setValueAsString(const String&) override {}

		private:
			Label& editor_;
		};

		Label& editor_;
	};
}

FxHotkeyLabel::FxHotkeyLabel(const String& name, const String& command) : name_(name), hotkey_editor_(command)
{
	hotkey_editor_.setHotkeyName(name);
	auto& theme = dynamic_cast<FxTheme&>(getLookAndFeel());

	label_.setJustificationType(Justification::topLeft);
	label_.setFont(theme.getSmallFont());
	label_.setText(TRANS(name_), NotificationType::dontSendNotification);

	addAndMakeVisible(label_);
	addAndMakeVisible(hotkey_editor_);
}

void FxHotkeyLabel::resized()
{
	auto editor_bounds = hotkey_editor_.getBounds();
	auto bounds = getLocalBounds();

	label_.setBounds(bounds.getX(), bounds.getY(), HOTKEY_LABEL_WIDTH, editor_bounds.getHeight());
	editor_bounds.setX(label_.getRight()+1);
	editor_bounds.setY(label_.getY());
	hotkey_editor_.setBounds(editor_bounds);
}

void FxHotkeyLabel::paint(Graphics& g)
{
	auto& theme = dynamic_cast<FxTheme&>(getLookAndFeel());

	label_.setJustificationType(Justification::topLeft);
	label_.setFont(theme.getSmallFont());
	label_.setText(TRANS(name_), NotificationType::dontSendNotification);

	Component::paint(g);
}

FxHotkeyEditor::FxHotkeyEditor(const String& command)
{
	command_ = command;

	FxController::getInstance().getHotkey(command, mod_, vk_);

	setWantsKeyboardFocus(true);
	setMouseClickGrabsKeyboardFocus(true);
	// Shows its focus with its own border (paint), not a second ring around it
	FxAccessibility::FocusRing::setDrawsOwnFocus(*this);

	auto& theme = dynamic_cast<FxTheme&>(getLookAndFeel());
	setFont(theme.getSmallFont().withHeight(12.5f));
	setJustificationType(Justification::centred);
	setKeyText();

	String tooltip = TRANS("Press Ctrl + Alt/Shift + 0-9/A-Z to change the hotkey");
	setTooltip(tooltip);

	setBounds(0, 0, HOTKEY_EDITOR_WIDTH, HOTKEY_EDITOR_HEIGHT);
}

void FxHotkeyEditor::setHotkeyName(const String& name)
{
	hotkey_name_ = name;
	updateAccessibleText();
}

std::unique_ptr<AccessibilityHandler> FxHotkeyEditor::createAccessibilityHandler()
{
	return std::make_unique<FxHotkeyEditorAccessibilityHandler>(*this);
}

void FxHotkeyEditor::updateAccessibleText()
{
	setTitle(TRANS(hotkey_name_));
}

bool FxHotkeyEditor::keyPressed(const KeyPress& key)
{
	if (key.getKeyCode() == KeyPress::deleteKey)
	{
		mod_ = 0;
		vk_ = 0;
		FxController::getInstance().setHotkey(command_, 0, 0);
		setKeyText();
		announceKeyText();
		return true;
	}

	int mod = 0;
	int vk = 0;

	auto modifiers = key.getModifiers();
	if (modifiers.isCtrlDown())
	{
		mod = MOD_CONTROL;
	}
	if (modifiers.isAltDown())
	{
		mod |= MOD_ALT;
	}
	else if (modifiers.isShiftDown())
	{
		mod |= MOD_SHIFT;
	}

	if ((mod & MOD_CONTROL) == 0 || (mod & (MOD_ALT | MOD_SHIFT)) == 0)
	{
		return false;
	}

	auto keyCode = key.getKeyCode();
	if ((keyCode >= 0x30 && keyCode <= 0x39) || (keyCode >= 'A' && keyCode <= 'Z'))
	{
		vk = static_cast<int>(keyCode);
	}

	int saved_mod;
	int saved_vk;
	auto& controller = FxController::getInstance();
	if (controller.getHotkey(FxController::HK_CMD_ON_OFF, saved_mod, saved_vk))
	{
		if (mod == saved_mod && vk == saved_vk)
		{
			return false;
		}
	}
	if (controller.getHotkey(FxController::HK_CMD_OPEN_CLOSE, saved_mod, saved_vk))
	{
		if (mod == saved_mod && vk == saved_vk)
		{
			return false;
		}
	}
	if (controller.getHotkey(FxController::HK_CMD_NEXT_PRESET, saved_mod, saved_vk))
	{
		if (mod == saved_mod && vk == saved_vk)
		{
			return false;
		}
	}
	if (controller.getHotkey(FxController::HK_CMD_PREVIOUS_PRESET, saved_mod, saved_vk))
	{
		if (mod == saved_mod && vk == saved_vk)
		{
			return false;
		}
	}
	if (controller.getHotkey(FxController::HK_CMD_NEXT_OUTPUT, saved_mod, saved_vk))
	{
		if (mod == saved_mod && vk == saved_vk)
		{
			return false;
		}
	}

	if (vk != 0)
	{
		mod_ = mod;
		vk_ = vk;

		if (!FxController::getInstance().setHotkey(command_, mod_, vk_))
		{
			mod_ = 0;
			vk_ = 0;
		}

		setKeyText();
		announceKeyText();

		return true;
	}
	else
	{
		return false;
	}
}

void FxHotkeyEditor::focusGained(FocusChangeType)
{
	repaint();
}

void FxHotkeyEditor::focusLost(FocusChangeType)
{
	repaint();
}

void FxHotkeyEditor::paint(juce::Graphics& g)
{
	Label::paint(g);

	juce::Rectangle<int> bounds = getLocalBounds();

	// Focused (it is being edited, by keyboard or mouse): the border in the HotkeyBox focus style (FxTheme), in
	// place of the 1 pixel border. The corners are the style's in both states.
	auto focused = hasKeyboardFocus(false) && isEnabled();
	const auto& style = FxTheme::getFocusStyle(FxTheme::FocusKind::HotkeyBox);
	auto borderThickness = focused ? style.thickness : 1.0f;
	auto borderColour = focused ? FxTheme::getFocusColour(FxTheme::FocusKind::HotkeyBox) : getLookAndFeel().findColour(TextEditor::textColourId);

	auto& theme = dynamic_cast<FxTheme&>(getLookAndFeel());
	if (isEnabled())
	{
		if (FxController::getInstance().isValidHotkey(mod_, vk_))
		{
			setColour(Label::textColourId, theme.findColour(TextEditor::highlightedTextColourId));
		}
		else
		{
			setColour(Label::textColourId, theme.findColour(TextEditor::textColourId));
		}
	}
	else
	{
		setColour(Label::textColourId, theme.findColour(TextEditor::textColourId));
	}

	g.setColour(borderColour);
	g.drawRoundedRectangle(bounds.toFloat().reduced(borderThickness), style.corner_radius, borderThickness);
}

void FxHotkeyEditor::lookAndFeelChanged()
{
	Label::lookAndFeelChanged();

	if (auto* theme = dynamic_cast<FxTheme*>(&getLookAndFeel()))
	{
		setFont(theme->getSmallFont().withHeight(12.5f));   // font may change per language
	}

	setTooltip(TRANS("Press Ctrl + Alt/Shift + 0-9/A-Z to change the hotkey"));
	updateAccessibleText();
	setKeyText();   // re-translates "Not configured" / Ctrl / Alt / Shift
}

void FxHotkeyEditor::announceKeyText()
{
	// Read out the whole new shortcut. setKeyText() sends no value change event while the field has the
	// focus: screen readers would echo only the changed part of the text first (e.g. "capital O").
	auto text = key_text_.trim();
	while (text.contains("  "))
	{
		text = text.replace("  ", " ");
	}
	FxAccessibility::announce(text);
}

void FxHotkeyEditor::setKeyText()
{
	key_text_ = "";

	if (mod_ == 0)
	{
		key_text_ = TRANS("Not configured");
	}
	else
	{
		if (mod_ & MOD_CONTROL)
		{
			key_text_ = L" " + TRANS("Ctrl") + L" + ";
		}
		if (mod_ & MOD_ALT)
		{
			key_text_ += L" " + TRANS("Alt") + L" + ";
		}
		if (mod_ & MOD_SHIFT)
		{
			key_text_ += L" " + TRANS("Shift") + L" + ";
		}
	}

	if (mod_ != 0)
	{
		if ((vk_ >= 0x30 && vk_ <= 0x39) || (vk_ >= 'A' && vk_ <= 'Z'))
		{
			key_text_ += static_cast<WCHAR>(vk_);
		}
	}

	setText(key_text_, NotificationType::dontSendNotification);

	// While the field has the focus, a change comes from a key press here, and announceKeyText() reads it
	if (!hasKeyboardFocus(false))
	{
		if (auto* handler = getAccessibilityHandler())
		{
			handler->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
		}
	}
}
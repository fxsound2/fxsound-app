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

#include "FxPresetImportDialog.h"
#include "FxAccessibility.h"

// A read-only list of preset names, shown as a list. Screen readers see it as one text, a Tab stop,
// that reads the heading and the presets, e.g. "Presets successfully imported: Bass, Music". As a
// list they describe the table ("1 column, 1 of 2 selected") instead, and a TextEditor's text is not
// read at all.
class FxPresetNameList : public ListBox
{
public:
    FxPresetNameList(const String& heading, const StringArray& presets)
        : model_(*this, presets, dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel()).getNormalFont())
    {
        setModel(&model_);
        setTitle(presets.isEmpty() ? heading : heading + ": " + presets.joinIntoString(", "));
        setRowHeight(22);
        setColour(ListBox::backgroundColourId, findColour(TextEditor::backgroundColourId));
        setColour(ListBox::outlineColourId, findColour(TextEditor::outlineColourId));
        setOutlineThickness(1);

        // The rows are read as part of the title
        if (auto* list_viewport = getViewport())
            list_viewport->setAccessible(false);

        // Nothing to read in an empty list: skip it with Tab
        setWantsKeyboardFocus(!presets.isEmpty());
    }

    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<AccessibilityHandler>(*this, AccessibilityRole::staticText);
    }

private:
    void focusGained(FocusChangeType) override
    {
        repaint();
    }

    void focusLost(FocusChangeType) override
    {
        repaint();
    }

    struct Model : public ListBoxModel
    {
        Model(ListBox& list, const StringArray& presets, const Font& font) : list_(list), presets_(presets), font_(font) {}

        int getNumRows() override { return presets_.size(); }

        void paintListBoxItem(int row, Graphics& g, int width, int height, bool is_selected) override
        {
            if (!isPositiveAndBelow(row, presets_.size()))
                return;

            // The arrow keys select and scroll; show the selection only while the list has the focus
            if (is_selected && list_.hasKeyboardFocus(true))
            {
                g.fillAll(list_.findColour(TextEditor::highlightColourId));
            }

            g.setColour(list_.findColour(TextEditor::textColourId));
            g.setFont(font_);
            g.drawText(presets_[row], 6, 0, width - 12, height, Justification::centredLeft, true);
        }

        ListBox& list_;
        StringArray presets_;
        Font font_;
    };

    Model model_;
};

class FxImportCompleteMessage : public FxWindow
{
public:
    FxImportCompleteMessage(const StringArray& imported_presets, const StringArray& skipped_presets)
        : message_content_(imported_presets, skipped_presets)
    {
        setContent(&message_content_);
        setContentFocusFirst(true);
        setTitle(TRANS("Import Presets"));
        centreWithSize(getWidth(), getHeight());
        addToDesktop(0);
        toFront(true);
        setAlwaysOnTop(true);
    }
    ~FxImportCompleteMessage() = default;

    void closeButtonPressed() override
    {
        exitModalState(0);
        removeFromDesktop();
    }

private:
    class MessageComponent : public Component, public Button::Listener
    {
    public:
        MessageComponent(const StringArray& imported_presets, const StringArray& skipped_presets)
            : imported_presets_list_(TRANS("Presets successfully imported"), imported_presets),
              skipped_presets_list_(TRANS("Duplicate presets not imported"), skipped_presets),
              ok_button_(TRANS("OK"))
        {
            auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());

            imported_presets_label_.setText(TRANS("Presets successfully imported"), NotificationType::dontSendNotification);
            imported_presets_label_.setFont(theme.getNormalFont());
            imported_presets_label_.setColour(Label::ColourIds::textColourId, getLookAndFeel().findColour(TextButton::textColourOnId));
            imported_presets_label_.setJustificationType(Justification::topLeft);
            // The list below is named after this heading
            imported_presets_label_.setAccessible(false);
            addAndMakeVisible(imported_presets_label_);
            addAndMakeVisible(imported_presets_list_);

            skipped_presets_label_.setText(TRANS("Duplicate presets not imported"), NotificationType::dontSendNotification);
            skipped_presets_label_.setFont(theme.getNormalFont());
            skipped_presets_label_.setColour(Label::ColourIds::textColourId, getLookAndFeel().findColour(TextButton::textColourOnId));
            skipped_presets_label_.setJustificationType(Justification::topLeft);
            skipped_presets_label_.setAccessible(false);
            addAndMakeVisible(skipped_presets_label_);
            addAndMakeVisible(skipped_presets_list_);

            ok_button_.setMouseCursor(MouseCursor::PointingHandCursor);            
            ok_button_.setSize(BUTTON_WIDTH, BUTTON_HEIGHT);
            ok_button_.addListener(this);
            addAndMakeVisible(ok_button_);


            setSize(WIDTH, HEIGHT);
        }
        ~MessageComponent() = default;

    private:
        static constexpr int WIDTH = 350;
        static constexpr int HEIGHT = 340;
        static constexpr int BUTTON_WIDTH = 50;
        static constexpr int BUTTON_HEIGHT = 30;
        static constexpr int TEXT_HEIGHT = 20;
        static constexpr int LIST_HEIGHT = 100;

        void resized() override
        {
            auto bounds = getLocalBounds();
            bounds.setTop(10);
            bounds.reduce(20, 0);

            RectanglePlacement placement(RectanglePlacement::xLeft
                | RectanglePlacement::yTop
                | RectanglePlacement::doNotResize);

            auto component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), TEXT_HEIGHT);
            imported_presets_label_.setBounds(placement.appliedTo(component_area, bounds));

            bounds.setTop(imported_presets_label_.getBottom() + 10);

            component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), LIST_HEIGHT);
            imported_presets_list_.setBounds(placement.appliedTo(component_area, bounds));

            bounds.setTop(imported_presets_list_.getBottom() + 10);

            component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), TEXT_HEIGHT);
            skipped_presets_label_.setBounds(placement.appliedTo(component_area, bounds));

            bounds.setTop(skipped_presets_label_.getBottom() + 10);

            component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), LIST_HEIGHT);
            skipped_presets_list_.setBounds(placement.appliedTo(component_area, bounds));

            bounds.setTop(skipped_presets_list_.getBottom() + 20);

            component_area = juce::Rectangle<int>(0, 0, ok_button_.getWidth(), ok_button_.getHeight());
            placement = RectanglePlacement(RectanglePlacement::xMid
                | RectanglePlacement::yTop
                | RectanglePlacement::doNotResize);
            ok_button_.setBounds(placement.appliedTo(component_area, bounds));
        }

        void buttonClicked(Button* button) override
        {
            if (button == &ok_button_)
            {
                Component::getParentComponent()->exitModalState(0);
                Component::getParentComponent()->removeFromDesktop();
            }
        }

        Label imported_presets_label_;
        Label skipped_presets_label_;
        FxPresetNameList imported_presets_list_;
        FxPresetNameList skipped_presets_list_;
        TextButton ok_button_;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MessageComponent)
    };

    MessageComponent message_content_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxImportCompleteMessage)
};

FxPresetImportDialog::FxPresetImportDialog() : FxWindow("Import Presets")
{
    setContent(&preset_import_content_);
    setContentFocusFirst(true);

    centreWithSize(getWidth(), getHeight());
    addToDesktop(0);
    toFront(true);
    setAlwaysOnTop(true);

    // Put keyboard focus on the folder list once the dialog is modal, so screen reader users land
    // on the list of folders (as in the native folder picker) rather than on the path box.
    Component::SafePointer<FxPresetImportDialog> dialog(this);
    MessageManager::callAsync([dialog]() {
        if (dialog != nullptr)
        {
            dialog->preset_import_content_.focusFileList();
        }
    });
}

bool FxPresetImportDialog::keyPressed(const KeyPress& key)
{
    if (key == KeyPress::escapeKey)
    {
        exitModalState(0);
        removeFromDesktop();
        return true;
    }

    return Component::keyPressed(key);
}

void FxPresetImportDialog::closeButtonPressed()
{
    exitModalState(0);
    removeFromDesktop();
}

FxPresetImportDialog::PresetImportComponent::PresetImportComponent() : 
    import_dir_select_(FileBrowserComponent::FileChooserFlags::openMode | FileBrowserComponent::FileChooserFlags::canSelectDirectories, 
                       File::getSpecialLocation(File::SpecialLocationType::userDocumentsDirectory), nullptr, nullptr),
    import_button_(TRANS("Import"))
{
    auto& theme = dynamic_cast<FxTheme&>(LookAndFeel::getDefaultLookAndFeel());

    select_dir_label_.setText(TRANS("Select the folder which contains the presets..."), NotificationType::dontSendNotification);
    select_dir_label_.setFont(theme.getNormalFont());
    select_dir_label_.setColour(Label::ColourIds::textColourId, getLookAndFeel().findColour(TextButton::textColourOnId));

    import_dir_select_.setColour(FileBrowserComponent::ColourIds::currentPathBoxBackgroundColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
    import_dir_select_.setColour(FileBrowserComponent::ColourIds::currentPathBoxTextColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
    import_dir_select_.setColour(FileBrowserComponent::ColourIds::filenameBoxBackgroundColourId, Colour(FXCOLOR(DefaultFill)).withAlpha(1.0f));
    import_dir_select_.setColour(FileBrowserComponent::ColourIds::filenameBoxTextColourId, Colour(FXCOLOR(DefaultText)).withAlpha(1.0f));
    import_dir_select_.setFilenameBoxLabel(TRANS("Folder:"));
    import_dir_select_.setTitle(select_dir_label_.getText());

    select_dir_label_.setJustificationType(Justification::centredLeft);

    import_button_.setMouseCursor(MouseCursor::PointingHandCursor);
    import_button_.setSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    import_button_.addListener(this);

    import_dir_select_.addListener(this);

    if (auto* folder_box = findFolderBox())
    {
        // The folder box takes Escape for itself, which left the dialog open: close it from there too
        folder_box->onEscapeKey = [this]() {
            if (auto* dialog = Component::getParentComponent())
            {
                dialog->exitModalState(0);
                dialog->removeFromDesktop();
            }
        };
    }
    updateFolderBoxAccessibleName();

    addAndMakeVisible(select_dir_label_);
    addAndMakeVisible(import_button_);
    addAndMakeVisible(import_dir_select_);

    setSize(WIDTH, HEIGHT);

    Desktop::getInstance().addFocusChangeListener(this);
}

FxPresetImportDialog::PresetImportComponent::~PresetImportComponent()
{
    Desktop::getInstance().removeFocusChangeListener(this);
    import_dir_select_.removeListener(this);
}

void FxPresetImportDialog::PresetImportComponent::globalFocusChanged(Component* focused)
{
    auto* list = dynamic_cast<ListBox*>(import_dir_select_.getDisplayComponent());
    // An empty list needs no check: it has no row 0, so the scroll and the focus below do nothing. (The list's
    // model is getModel() in JUCE 6 and getListBoxModel() in later JUCE: don't use either, so both build.)
    if (list == nullptr || focused != list)
        return;

    // The list itself got the focus (the dialog opened, or Tab): move the screen reader's focus to the selected
    // folder, or to the first folder, so the user hears where they are. Don't select the first folder: JUCE would
    // put its name in the folder box, and Import would then search that subfolder instead of the folder shown.
    // The first Down arrow selects it. The row may have been scrolled out of view (mouse wheel), leaving it no
    // component to focus: scroll it back first.
    auto row = jmax(0, list->getLastRowSelected());
    list->scrollToEnsureRowIsOnscreen(row);
    FxAccessibility::focusListRowAsync(*list, row);
}

void FxPresetImportDialog::PresetImportComponent::resized()
{
    auto bounds = getLocalBounds();
    bounds.setTop(10);
    bounds.reduce(20, 0);

    RectanglePlacement placement(RectanglePlacement::xLeft
                                | RectanglePlacement::yTop
                                | RectanglePlacement::doNotResize);
    auto component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), TEXT_HEIGHT);
    select_dir_label_.setBounds(placement.appliedTo(component_area, bounds));

    bounds.setTop(select_dir_label_.getBottom() + 10);

    component_area = juce::Rectangle<int>(0, 0, bounds.getWidth(), DIR_SELECTION_HEIGHT);
    import_dir_select_.setBounds(placement.appliedTo(component_area, bounds));

    bounds.setTop(import_dir_select_.getBottom() + 10);

    component_area = juce::Rectangle<int>(0, 0, import_button_.getWidth(), import_button_.getHeight());
    placement = RectanglePlacement(RectanglePlacement::xRight
                                  | RectanglePlacement::yTop
                                  | RectanglePlacement::doNotResize);
    import_button_.setBounds(placement.appliedTo(component_area, bounds));
}

void FxPresetImportDialog::PresetImportComponent::focusFileList()
{
    if (auto* list = dynamic_cast<Component*>(import_dir_select_.getDisplayComponent()))
    {
        list->grabKeyboardFocus();
    }
}

void FxPresetImportDialog::PresetImportComponent::selectionChanged()
{
    // Have screen readers announce the folder selected with the arrow keys. Only while the list has the focus:
    // typing in the folder box also calls this, and must keep the focus in the box.
    auto* list = dynamic_cast<ListBox*>(import_dir_select_.getDisplayComponent());
    if (list != nullptr && list->hasKeyboardFocus(true))
    {
        FxAccessibility::focusListRowAsync(*list, list->getLastRowSelected());
    }

    // The user is typing a folder in the folder box: clear the list's selection. When the box loses the focus
    // (e.g. Import is clicked), JUCE puts the selected folder back in the box over the typed one, unless no
    // folder is selected.
    auto* folder_box = findFolderBox();
    if (list != nullptr && folder_box != nullptr && folder_box->hasKeyboardFocus(false) && list->getNumSelectedRows() > 0)
    {
        list->deselectAllRows();
    }

    // Called for selection changes and for typing in the folder box
    updateFolderBoxAccessibleName();
}

TextEditor* FxPresetImportDialog::PresetImportComponent::findFolderBox() const
{
    for (auto* child : import_dir_select_.getChildren())
    {
        if (auto* editor = dynamic_cast<TextEditor*>(child))
        {
            return editor;
        }
    }
    return nullptr;
}

void FxPresetImportDialog::PresetImportComponent::updateFolderBoxAccessibleName()
{
    // JUCE's TextEditor exposes its text only through the UIA Text pattern, which Narrator does not
    // read for an edit box (it reads the Value pattern, which JUCE does not provide). Put the folder
    // name in the accessible name so screen readers read it, e.g. "Folder, Presets".
    auto* folder_box = findFolderBox();
    if (folder_box == nullptr)
    {
        return;
    }

    auto text = folder_box->getText().trim();
    auto title = text.isEmpty() ? TRANS("Folder") : TRANS("Folder") + ", " + text;
    if (folder_box->getTitle() != title)
    {
        folder_box->setTitle(title);
        if (auto* handler = folder_box->getAccessibilityHandler())
        {
            handler->notifyAccessibilityEvent(AccessibilityEvent::titleChanged);
        }
    }
}

void FxPresetImportDialog::PresetImportComponent::buttonClicked(Button* button)
{
    if (button == &import_button_)
    {
        auto import_path = import_dir_select_.getSelectedFile(0);
        FileSearchPath preset_search_path(import_path.getFullPathName());
        auto preset_paths = preset_search_path.findChildFiles(File::findFiles, false, "*.fac");
        if (preset_paths.isEmpty())
        {
            FxConfirmationMessage::showMessage(TRANS("Preset files not found in the selected folder."), FxConfirmationMessage::Style::OK);
            return;
        }
        StringArray imported_presets;
        StringArray skipped_presets;

        FxController::getInstance().importPresets(preset_paths, imported_presets, skipped_presets);

        Component::getParentComponent()->exitModalState(0);
        Component::getParentComponent()->removeFromDesktop();

        auto* import_complete_message = new FxImportCompleteMessage(imported_presets, skipped_presets);
        import_complete_message->enterModalState(true, nullptr, true);
    }
}


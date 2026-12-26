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

#pragma once

#include <JuceHeader.h>
#include "FxTheme.h"

// Screen reader helpers shared by the FxSound dialogs, limited to APIs that exist in both
// JUCE 6.1.6 (x86, Windows 7) and JUCE 9.x.
namespace FxAccessibility
{
    // Has the screen reader speak a status message, e.g. a change that does not move the focus.
    // On Windows, JUCE's AccessibilityHandler::postAnnouncement speaks with a separate SAPI voice
    // that talks over Narrator. This raises a UI Automation notification instead, which the screen
    // reader speaks in its own voice and queue. interrupt: speak now and drop older notifications,
    // instead of waiting for the screen reader to finish what it is reading.
    // Narrows a check box, link or text label to the width of its text, so that the focus ring drawn around it
    // fits the text. Call it after laying the control out at its full width (it never widens a control), and lay
    // out again when the text changes, e.g. after a language change.
    void fitWidthToText(Component& control);

    // source: raise it on this component's element instead of the focused control's, for a window that
    // shows a message without taking the focus, such as a notification.
    void announce(const String& text, bool interrupt = true, Component* source = nullptr);

    // Draws a ring around the control that has keyboard focus (WCAG 2.4.7), in a colour that contrasts
    // with both themes. Like a browser's :focus-visible, only when the focus did not move with a mouse
    // click: clicking a control shows no ring. The ring is a sibling drawn above the control, so
    // controls need no painting changes. Create one for the lifetime of the main window.
    class FocusRing : private FocusChangeListener, private ComponentListener, private MouseListener
    {
    public:
        FocusRing();
        ~FocusRing() override;

        // Whether to watch mouse clicks, to tell a click focus from a keyboard one. A global mouse listener
        // makes JUCE poll the mouse position on a timer, so turn it off while the window is hidden.
        void setMouseTracking(bool on);

        // For a control that shows its keyboard focus itself (its own outline, or its hover image)
        static void setDrawsOwnFocus(Component& component)
        {
            component.getProperties().set(drawsOwnFocusProperty, true);
        }

        // Give a control a ring style (FxTheme::getFocusStyle) other than the one for its type
        static constexpr const char* focusKindProperty = "FxFocusKind";
        static void setFocusKind(Component& component, FxTheme::FocusKind kind)
        {
            component.getProperties().set(focusKindProperty, static_cast<int>(kind));
        }

        // Whether such a control should show its focus now: it has the keyboard focus, and did not get it
        // with a mouse click
        static bool showsFocus(const Component& component)
        {
            return component.hasKeyboardFocus(false) && !focus_by_mouse_;
        }

    private:
        void globalFocusChanged(Component* focused) override;
        void mouseDown(const MouseEvent&) override;
        void componentMovedOrResized(Component&, bool, bool) override { update(); }
        void componentVisibilityChanged(Component&) override { update(); }
        void componentParentHierarchyChanged(Component&) override { update(); }
        void componentBeingDeleted(Component&) override { setTarget(nullptr); }

        void setTarget(Component* target);
        void update();

        Component* target_ = nullptr;
        std::unique_ptr<Component> ring_;
        uint32 last_mouse_down_ = 0;
        bool mouse_tracking_ = false;

        static constexpr const char* drawsOwnFocusProperty = "FxDrawsOwnFocus";

        static inline bool focus_by_mouse_ = false;

        JUCE_DECLARE_NON_COPYABLE(FocusRing)
    };

    // A ListBox keeps keyboard focus on itself and only reports a selection change on the list,
    // which Narrator does not read. Moving the accessibility focus to the selected row's element
    // makes screen readers announce the row's name (ListBoxModel::getNameForRow) as the user
    // moves through the list with the arrow keys. Keyboard focus stays on the ListBox.
    inline void focusListRow(ListBox& list, int row)
    {
        // Only when the list itself has keyboard focus, not a control inside one of its rows
        if (row < 0 || !list.hasKeyboardFocus(false))
            return;

        auto* viewport = list.getViewport();
        auto* content = viewport != nullptr ? viewport->getViewedComponent() : nullptr;
        if (content == nullptr)
            return;

        for (auto* child : content->getChildren())
        {
            if (child->isVisible() && list.getRowNumberOfComponent(child) == row)
            {
                if (auto* handler = child->getAccessibilityHandler())
                    handler->grabFocus();
                return;
            }
        }
    }

    // As focusListRow, but after the ListBox has finished updating and scrolling the rows. Not if the focus
    // has left the list by then (e.g. the user tabbed or clicked into another control).
    inline void focusListRowAsync(ListBox& list, int row)
    {
        Component::SafePointer<ListBox> safe_list(&list);
        MessageManager::callAsync([safe_list, row]() {
            if (safe_list != nullptr && safe_list->hasKeyboardFocus(true))
                focusListRow(*safe_list, row);
        });
    }
}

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

// Screen reader helpers shared by the FxSound dialogs, limited to APIs that exist in both
// JUCE 6.1.6 (x86, Windows 7) and JUCE 9.x.
namespace FxAccessibility
{
    // Has the screen reader speak a status message, e.g. a change that does not move the focus.
    // On Windows, JUCE's AccessibilityHandler::postAnnouncement speaks with a separate SAPI voice
    // that talks over Narrator. This raises a UI Automation notification instead, which the screen
    // reader speaks in its own voice and queue. interrupt: speak now and drop older notifications,
    // instead of waiting for the screen reader to finish what it is reading.
    void announce(const String& text, bool interrupt = true);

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

    // As focusListRow, but after the ListBox has finished updating and scrolling the rows.
    inline void focusListRowAsync(ListBox& list, int row)
    {
        Component::SafePointer<ListBox> safe_list(&list);
        MessageManager::callAsync([safe_list, row]() {
            if (safe_list != nullptr)
                focusListRow(*safe_list, row);
        });
    }
}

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

#include "FxAccessibility.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <UIAutomation.h>
 #pragma comment(lib, "oleaut32.lib")
#endif

namespace FxAccessibility
{
#if JUCE_WINDOWS
    namespace
    {
        // Loaded at run time: UiaRaiseNotificationEvent needs Windows 10 1709 or later
        struct UiaFunctions
        {
            using RaiseNotificationEvent = HRESULT(WINAPI*)(IRawElementProviderSimple*, NotificationKind, NotificationProcessing, BSTR, BSTR);
            using ClientsAreListening = BOOL(WINAPI*)();

            RaiseNotificationEvent raise_notification_event = nullptr;
            ClientsAreListening clients_are_listening = nullptr;

            UiaFunctions()
            {
                auto module = GetModuleHandleW(L"UIAutomationCore.dll");
                if (module == nullptr)
                    module = LoadLibraryExW(L"UIAutomationCore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (module == nullptr)
                    return;

                raise_notification_event = reinterpret_cast<RaiseNotificationEvent>(GetProcAddress(module, "UiaRaiseNotificationEvent"));
                clients_are_listening = reinterpret_cast<ClientsAreListening>(GetProcAddress(module, "UiaClientsAreListening"));
            }

            bool isAvailable() const
            {
                return raise_notification_event != nullptr && clients_are_listening != nullptr;
            }
        };

        // A control's own UI Automation element.
        // JUCE's AccessibilityNativeHandle is a COM object whose first base is IRawElementProviderSimple
        // (JUCE 6.1.6 and 9.x), so its address is a COM interface pointer; ask it for the interface
        // rather than relying on that further.
        IRawElementProviderSimple* elementProvider(Component& component)
        {
            auto* handler = component.getAccessibilityHandler();
            auto* native = handler != nullptr ? handler->getNativeImplementation() : nullptr;
            if (native == nullptr)
                return nullptr;

            IRawElementProviderSimple* provider = nullptr;
            auto* unknown = reinterpret_cast<IUnknown*>(native);
            if (FAILED(unknown->QueryInterface(__uuidof(IRawElementProviderSimple), reinterpret_cast<void**>(&provider))))
                return nullptr;

            return provider;
        }

        bool raiseNotification(const String& text, bool interrupt)
        {
            static const UiaFunctions uia;
            if (!uia.isAvailable())
                return false;

            // No screen reader or other UI Automation client to tell
            if (!uia.clients_are_listening())
                return true;

            // Raise it on the focused control, or the nearest parent with a UI Automation element.
            // Not on the window (UiaHostProviderFromHwnd): notifications raised there do not reach clients.
            IRawElementProviderSimple* provider = nullptr;
            for (auto* c = Component::getCurrentlyFocusedComponent(); c != nullptr && provider == nullptr; c = c->getParentComponent())
                provider = elementProvider(*c);

            // Nothing in FxSound has the focus: drop the message rather than speak over the screen reader
            // with JUCE's separate voice
            if (provider == nullptr)
                return true;

            auto display_text = SysAllocString(text.toWideCharPointer());
            auto activity_id = SysAllocString(L"FxSound.Announcement");
            auto result = uia.raise_notification_event(provider, NotificationKind_ActionCompleted,
                                                       interrupt ? NotificationProcessing_ImportantMostRecent : NotificationProcessing_All,
                                                       display_text, activity_id);
            SysFreeString(activity_id);
            SysFreeString(display_text);
            provider->Release();

            return SUCCEEDED(result);
        }
    }
#endif

    void announce(const String& text, bool interrupt)
    {
        if (text.isEmpty())
            return;

#if JUCE_WINDOWS
        if (raiseNotification(text, interrupt))
            return;
#endif

        // Windows 7 has no UI Automation notifications
        AccessibilityHandler::postAnnouncement(text, interrupt ? AccessibilityHandler::AnnouncementPriority::high
                                                               : AccessibilityHandler::AnnouncementPriority::medium);
    }
}

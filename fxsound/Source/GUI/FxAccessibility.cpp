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
#include "FxTheme.h"
#include "FxHyperlink.h"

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

        bool raiseNotification(const String& text, bool interrupt, Component* source)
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
            for (auto* c = source != nullptr ? source : Component::getCurrentlyFocusedComponent(); c != nullptr && provider == nullptr; c = c->getParentComponent())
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

    void announce(const String& text, bool interrupt, Component* source)
    {
        if (text.isEmpty())
            return;

#if JUCE_WINDOWS
        if (raiseNotification(text, interrupt, source))
            return;
#endif

        // Windows 7 has no UI Automation notifications
        AccessibilityHandler::postAnnouncement(text, interrupt ? AccessibilityHandler::AnnouncementPriority::high
                                                               : AccessibilityHandler::AnnouncementPriority::medium);
    }

    namespace
    {
        class RingComponent : public Component
        {
        public:
            RingComponent()
            {
                setInterceptsMouseClicks(false, false);
                // Only a drawing: not an element for screen readers
                setAccessible(false);
            }

            void setKind(FxTheme::FocusKind kind)
            {
                kind_ = kind;
                repaint();
            }

            void paint(Graphics& g) override
            {
                const auto& style = FxTheme::getFocusStyle(kind_);
                g.setColour(FxTheme::getFocusColour(kind_));
                g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(style.thickness / 2), style.corner_radius, style.thickness);
            }

        private:
            FxTheme::FocusKind kind_ = FxTheme::FocusKind::Control;
        };

        // Which ring style (FxTheme::getFocusStyle) a control gets
        FxTheme::FocusKind focusKind(Component& control)
        {
            auto set_kind = control.getProperties()[FocusRing::focusKindProperty];
            if (!set_kind.isVoid())
                return static_cast<FxTheme::FocusKind>(static_cast<int>(set_kind));

            const auto& icon = FxTheme::getFocusStyle(FxTheme::FocusKind::IconButton);
            if (dynamic_cast<Button*>(&control) != nullptr && control.getWidth() < icon.size && control.getHeight() < icon.size)
                return FxTheme::FocusKind::IconButton;
            if (dynamic_cast<ToggleButton*>(&control) != nullptr)
                return FxTheme::FocusKind::CheckBox;
            if (dynamic_cast<HyperlinkButton*>(&control) != nullptr)
                return FxTheme::FocusKind::Link;
            return FxTheme::FocusKind::Control;
        }

        bool isControl(Component* component, const Identifier& draws_own_focus)
        {
            if (component == nullptr || component->isOnDesktop() || component->getParentComponent() == nullptr
                || component->getProperties()[draws_own_focus])
                return false;

            // A combo box draws its own focus outline, also when its text box has the focus
            if (component->findParentComponentOfClass<ComboBox>() != nullptr)
                return false;

            // Controls only, not windows or panes that take the focus to handle keys
            auto* handler = component->getAccessibilityHandler();
            if (handler == nullptr)
                return false;

            switch (handler->getRole())
            {
                case AccessibilityRole::window:
                case AccessibilityRole::dialogWindow:
                case AccessibilityRole::group:
                case AccessibilityRole::unspecified:
                case AccessibilityRole::ignored:
                // Sliders and combo boxes draw their own focus outline (FxTheme)
                case AccessibilityRole::slider:
                case AccessibilityRole::comboBox:
                // Text boxes draw their outline in the focus colour (FxTheme::drawTextEditorOutline)
                case AccessibilityRole::editableText:
                    return false;
                default:
                    return true;
            }
        }
    }

    FocusRing::FocusRing()
    {
        Desktop::getInstance().addFocusChangeListener(this);
    }

    FocusRing::~FocusRing()
    {
        setMouseTracking(false);
        Desktop::getInstance().removeFocusChangeListener(this);
        setTarget(nullptr);
    }

    void FocusRing::setMouseTracking(bool on)
    {
        if (mouse_tracking_ == on)
            return;

        mouse_tracking_ = on;
        if (on)
            Desktop::getInstance().addGlobalMouseListener(this);
        else
            Desktop::getInstance().removeGlobalMouseListener(this);
    }

    void FocusRing::mouseDown(const MouseEvent&)
    {
        last_mouse_down_ = Time::getMillisecondCounter();
    }

    void FocusRing::globalFocusChanged(Component* focused)
    {
        // A click focuses what it clicks: no ring then. Focus changes are reported asynchronously, shortly
        // after the click. (MouseInputSource::getLastMouseDownTime is not comparable with the current time.)
        auto by_mouse = ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()
                        || Time::getMillisecondCounter() - last_mouse_down_ < 500;

        focus_by_mouse_ = by_mouse;
        setTarget(!by_mouse && isControl(focused, drawsOwnFocusProperty) ? focused : nullptr);

        // A control that draws its own focus painted before this was known
        if (focused != nullptr && focused->getProperties()[drawsOwnFocusProperty])
            focused->repaint();
    }

    void FocusRing::setTarget(Component* target)
    {
        if (target_ == target)
            return;

        if (target_ != nullptr)
            target_->removeComponentListener(this);

        ring_.reset();
        target_ = target;

        if (target_ != nullptr)
        {
            target_->addComponentListener(this);
            ring_ = std::make_unique<RingComponent>();
            update();
        }
    }

    void FocusRing::update()
    {
        if (target_ == nullptr || ring_ == nullptr)
            return;

        auto* parent = target_->getParentComponent();
        if (parent == nullptr)
        {
            ring_->setVisible(false);
            return;
        }

        // Just outside the control, with the same margin on every side, in the style for its kind of control
        auto kind = focusKind(*target_);
        const auto& style = FxTheme::getFocusStyle(kind);
        static_cast<RingComponent*>(ring_.get())->setKind(kind);

        auto bounds = target_->getBounds();
        juce::Rectangle<int> ring;
        if (kind == FxTheme::FocusKind::IconButton || kind == FxTheme::FocusKind::SmallIconButton)
        {
            // Icon buttons of different sizes (title bar, device rows) all get the same square ring
            ring = juce::Rectangle<int>(style.size, style.size).withCentre(bounds.getCentre());
        }
        else if (kind == FxTheme::FocusKind::CheckBox)
        {
            // A check box is taller than its tick box and text. LookAndFeel_V4 leaves 4 pixels left of the tick
            // box and right of the text (with fitWidthToText): measure the margin from the tick box and text
            constexpr int padding = 4;
            auto tick_size = roundToInt(jmin(15.0f, static_cast<float>(bounds.getHeight()) * 0.75f) * 1.1f);
            auto margin = roundToInt(style.margin);
            ring = bounds.withSizeKeepingCentre(bounds.getWidth() + 2 * (margin - padding), tick_size + 2 * margin);
        }
        else
        {
            ring = bounds.expanded(roundToInt(style.margin));
        }

        // A component clips what it draws to its own bounds. A control at the edge of its parent, such as the
        // title bar's Close button, has its ring drawn by the nearest ancestor that has room for all of it.
        auto* host = parent;
        while (!host->getLocalBounds().contains(ring) && !host->isOnDesktop() && host->getParentComponent() != nullptr)
        {
            ring = host->getParentComponent()->getLocalArea(host, ring);
            bounds = host->getParentComponent()->getLocalArea(host, bounds);
            host = host->getParentComponent();
        }

        // No ancestor has room: shrink the ring evenly rather than cut it off on one side, so the control stays
        // in its centre
        auto area = host->getLocalBounds();
        if (!area.contains(ring))
        {
            auto room = jmax(0, jmin(bounds.getX() - area.getX(), bounds.getY() - area.getY(),
                                     area.getRight() - bounds.getRight(), area.getBottom() - bounds.getBottom()));
            ring = bounds.expanded(jmin(room, (ring.getWidth() - bounds.getWidth()) / 2),
                                   jmin(room, (ring.getHeight() - bounds.getHeight()) / 2));
        }

        // Just above the control in its parent, so siblings it overlaps do not cover it; on top in an ancestor
        if (ring_->getParentComponent() != host)
        {
            if (auto* old_host = ring_->getParentComponent())
                old_host->removeChildComponent(ring_.get());

            host->addChildComponent(ring_.get(), host == parent ? parent->getIndexOfChildComponent(target_) + 1 : -1);
        }

        ring_->setBounds(ring.getIntersection(area));
        ring_->setVisible(target_->isVisible());
    }

    void fitWidthToText(Component& control)
    {
        auto text_width = [](const Font& font, const String& text)
        {
#if JUCE_MAJOR_VERSION >= 8
            return static_cast<int>(std::ceil(GlyphArrangement::getStringWidth(font, text)));
#else
            return font.getStringWidth(text);
#endif
        };

        auto width = control.getWidth();
        auto fitted = width;

        if (auto* link = dynamic_cast<FxHyperlink*>(&control))
        {
            fitted = link->getTextWidth() + 4;
        }
        else if (auto* toggle = dynamic_cast<ToggleButton*>(&control))
        {
            // The look and feel's width for its tick box and text
            toggle->changeWidthToFitText();
            fitted = toggle->getWidth();
        }
        else if (auto* label = dynamic_cast<Label*>(&control))
        {
            fitted = text_width(label->getFont(), label->getText()) + label->getBorderSize().getLeftAndRight() + 4;
        }

        control.setSize(jmin(width, fitted), control.getHeight());
    }
}

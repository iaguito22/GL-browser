#pragma once
#include "chrome.hpp"
#include <UIAutomation.h>

// 1 = on or selected, 0 = off, -1 = the control has no state.
static int controlState(int action, int i) {
    const auto &s = ui->settingsState;
    switch (action) {
    case ACT_SET_CAT:
        return ui->settingsCat == i;
    case ACT_SET_ADBLOCK:
        return s.adblockLevel == i;
    case ACT_SET_ENGINE:
        return s.searchEngine == i;
    case ACT_SET_TAB_LAYOUT:
        return s.tabLayout == i;
    case ACT_SET_BG_MODE:
        return s.bgMode == i;
    case ACT_SET_TAB_STYLE:
        return s.activeTabStyle == i;
    case ACT_SET_TAB_DENSITY:
        return s.tabDensity == i;
    case ACT_SET_FAV_LAYOUT:
        return s.favLayout == i;
    case ACT_SET_SPACE_ICON:
        return spaceIconIndex(ui->space) == i;
    case 29:
        return spaceAccentIndex(ui->space) == i;
    case ACT_SET_CORNER_NODE:
        return ui->selectedCornerIdx == i;
    case ACT_SET_TRANSPARENCY:
        return s.transparency;
    case ACT_SET_BG_PER_SPACE:
        return s.bgPerSpace;
    case ACT_SET_AUTOREVEAL:
        return s.sidebarAutoReveal;
    case ACT_SET_COMPACT_FLOAT:
        return s.compactFloatUrl;
    case ACT_SAVE_SETTINGS:
        return s.saveSettings;
    case ACT_RESTORE_TABS:
        return s.restoreTabs;
    case ACT_SUBPIXEL_TEXT:
        return s.subpixelText;
    case ACT_GLANCE_LINKS:
        return s.glanceLinks;
    case ACT_YOUTUBE_ADS:
        return s.youtubeAds;
    case ACT_TWITCH_ADS:
        return s.twitchAds;
    case ACT_YOUTUBE_LIGHT:
        return s.youtubeLight;
    case ACT_SET_TAB_DOCK:
        return s.tabDock;
    case ACT_SET_REDUCED:
        return s.reducedMotion;
    case ACT_SET_COSMETIC:
        return s.cosmeticFilter;
    case ACT_SET_REDIRECTS:
        return s.blockRedirects;
    case ACT_SET_CLICK_TO_PLAY:
        return s.clickToPlay;
    case ACT_SET_LAN_TOGGLE:
        return lan::isRunning();
    }
    return -1;
}

// UI Automation for the Settings dialog, which is drawn and therefore invisible to screen readers otherwise.
// UIAutomationCore.dll is loaded the first time an assistive tool asks, so nobody else pays for it.
namespace uia {
static decltype(&UiaReturnRawElementProvider) returnProvider = nullptr;
static decltype(&UiaHostProviderFromHwnd) hostProvider = nullptr;
static decltype(&UiaRaiseAutomationEvent) raiseEvent = nullptr;

static bool load() {
    if (!raiseEvent) {
        if (HMODULE m = LoadLibraryW(L"UIAutomationCore.dll")) {
            auto get = [m](const char *name) { return reinterpret_cast<void *>(GetProcAddress(m, name)); };
            returnProvider = reinterpret_cast<decltype(returnProvider)>(get("UiaReturnRawElementProvider"));
            hostProvider = reinterpret_cast<decltype(hostProvider)>(get("UiaHostProviderFromHwnd"));
            raiseEvent = reinterpret_cast<decltype(raiseEvent)>(get("UiaRaiseAutomationEvent"));
        }
    }
    return returnProvider && hostProvider && raiseEvent;
}

static wstring nameOf(const Control &c) {
    if (c.name)
        return c.name;
    const wstring n = std::to_wstring(c.index + 1);
    switch (c.action) {
    case ACT_SET_CLOSE:
        return T(L"Close settings");
    case ACT_SET_CORNER_NODE:
        return T(L"Corner color ") + n;
    case ACT_SET_PICKER_SV:
        return T(L"Saturation and brightness");
    case ACT_SET_PICKER_HUE:
        return T(L"Hue");
    case ACT_SET_PICKER_SWATCH:
        return T(L"Color swatch ") + n;
    case ACT_SET_PICKER_COPY:
        return T(L"Copy color code");
    case ACT_SET_PICKER_PASTE:
        return T(L"Paste color code");
    case ACT_SET_PICKER_CLOSE:
        return T(L"Close color picker");
    case ACT_SET_SPACE_ICON:
        return T(L"Space icon ") + n;
    case 29:
        return T(L"Space accent ") + n;
    case ACT_SET_RESET_APPEARANCE:
        return T(L"Reset appearance");
    case ACT_SET_ALLOW_DEL:
        return c.index < int(ui->settingsState.allowlist.size()) ? T(L"Remove ") + ui->settingsState.allowlist[size_t(c.index)]
                                                             : wstring{};
    case ACT_RELEASE_IDLE:
        return T(L"Release idle tabs");
    case ACT_SET_EXPORT:
        return T(L"Export JSON");
    case ACT_SET_IMPORT:
        return T(L"Import JSON");
    case ACT_SET_LAN_COPY:
        return T(L"Copy sync address");
    }
    return L"Control";
}
static bool isSlider(int a) { return a == ACT_SET_SLIDER || a == ACT_SET_PICKER_HUE; }
static CONTROLTYPEID typeOf(int a) {
    if (isSlider(a))
        return UIA_SliderControlTypeId;
    if (a == ACT_SET_CAT)
        return UIA_TabItemControlTypeId;
    if (controlState(a, 0) < 0)
        return UIA_ButtonControlTypeId;
    return isRadio(a) || a == ACT_SET_CORNER_NODE ? UIA_RadioButtonControlTypeId : UIA_CheckBoxControlTypeId;
}
static BSTR text(const wstring &s) { return SysAllocStringLen(s.data(), UINT(s.size())); }

// action -2 = the GL-browser window, -1 = the dialog, otherwise the control with that action and index.
class Element final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRawElementProviderSimple, IRawElementProviderFragment,
                                          IRawElementProviderFragmentRoot, IInvokeProvider, IToggleProvider,
                                          ISelectionItemProvider, IRangeValueProvider> {
    int action, index;
    WindowState *window = ui;
    std::weak_ptr<WindowState::Lifetime> alive = ui->lifetime;

    int find() const {
        for (size_t i = 0; settingsOpen() && i < ui->controls.size(); i++)
            if (ui->controls[i].action == action && ui->controls[i].index == index)
                return int(i);
        return -1;
    }
    HRESULT activate() const {
        if (find() < 0)
            return UIA_E_ELEMENTNOTAVAILABLE;
        click(action, index);
        return S_OK;
    }

  public:
    Element(int a, int i) : action(a), index(i) {}
    template <typename T> static HRESULT give(int a, int i, T **out) {
        *out = Make<Element>(a, i).Detach();
        return S_OK;
    }
    template <typename T> static HRESULT giveControl(int i, T **out) {
        *out = nullptr;
        return i >= 0 && i < int(ui->controls.size()) ? give(ui->controls[size_t(i)].action, ui->controls[size_t(i)].index, out)
                                                  : S_OK;
    }

    IFACEMETHODIMP get_ProviderOptions(ProviderOptions *o) override {
        *o = ProviderOptions(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    IFACEMETHODIMP GetPatternProvider(PATTERNID id, IUnknown **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = nullptr;
        if (action < 0)
            return S_OK;
        const bool state = controlState(action, index) >= 0, radio = isRadio(action) || action == ACT_SET_CORNER_NODE;
        if (id == UIA_RangeValuePatternId && isSlider(action))
            *out = static_cast<IRangeValueProvider *>(this);
        else if (id == UIA_TogglePatternId && state && !radio)
            *out = static_cast<IToggleProvider *>(this);
        else if (id == UIA_SelectionItemPatternId && radio)
            *out = static_cast<ISelectionItemProvider *>(this);
        else if (id == UIA_InvokePatternId && !state && !isSlider(action) && action != ACT_SET_PICKER_SV)
            *out = static_cast<IInvokeProvider *>(this);
        if (*out)
            AddRef();
        return S_OK;
    }
    IFACEMETHODIMP GetPropertyValue(PROPERTYID id, VARIANT *v) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        VariantInit(v);
        auto flag = [v](bool on) {
            v->vt = VT_BOOL;
            v->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE;
        };
        auto str = [v](const wstring &s) {
            v->vt = VT_BSTR;
            v->bstrVal = text(s);
        };
        if (action == -2)
            return S_OK; // the window describes itself
        const int at = find();
        switch (id) {
        case UIA_NamePropertyId:
            str(action == -1 ? T(L"Settings") : at < 0 ? L"" : nameOf(ui->controls[size_t(at)]));
            break;
        case UIA_AutomationIdPropertyId:
            str(action == -1 ? L"settings" : L"settings-" + std::to_wstring(action) + L"-" + std::to_wstring(index));
            break;
        case UIA_ControlTypePropertyId:
            v->vt = VT_I4;
            v->lVal = action == -1 ? UIA_WindowControlTypeId : typeOf(action);
            break;
        case UIA_IsDialogPropertyId:
            flag(action == -1);
            break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId:
        case UIA_IsEnabledPropertyId:
            flag(true);
            break;
        case UIA_IsKeyboardFocusablePropertyId:
            flag(action >= 0);
            break;
        case UIA_HasKeyboardFocusPropertyId:
            flag(action >= 0 && ui->kbFocus.action == action && ui->kbFocus.index == index);
            break;
        case UIA_IsOffscreenPropertyId:
            flag(at >= 0 && action != ACT_SET_CAT && action != ACT_SET_CLOSE &&
                 (ui->controls[size_t(at)].rect.GetBottom() < ui->settingsPaneTop || ui->controls[size_t(at)].rect.Y > ui->settingsPaneBottom));
            break;
        }
        return S_OK;
    }
    IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = nullptr;
        return action == -2 ? hostProvider(ui->win, out) : S_OK;
    }

    IFACEMETHODIMP Navigate(NavigateDirection d, IRawElementProviderFragment **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = nullptr;
        const int n = int(ui->controls.size());
        if (!settingsOpen())
            return S_OK;
        if (action == -2)
            return d == NavigateDirection_FirstChild || d == NavigateDirection_LastChild ? give(-1, 0, out) : S_OK;
        if (action == -1)
            return d == NavigateDirection_Parent       ? give(-2, 0, out)
                   : d == NavigateDirection_FirstChild ? giveControl(0, out)
                   : d == NavigateDirection_LastChild  ? giveControl(n - 1, out)
                                                       : S_OK;
        const int at = find();
        return d == NavigateDirection_Parent                       ? give(-1, 0, out)
               : at >= 0 && d == NavigateDirection_NextSibling     ? giveControl(at + 1, out)
               : at >= 0 && d == NavigateDirection_PreviousSibling ? giveControl(at - 1, out)
                                                                   : S_OK;
    }
    IFACEMETHODIMP GetRuntimeId(SAFEARRAY **out) override {
        *out = nullptr;
        if (action == -2)
            return S_OK;
        int id[3] = {UiaAppendRuntimeId, action, index};
        *out = SafeArrayCreateVector(VT_I4, 0, 3);
        for (LONG i = 0; *out && i < 3; i++)
            SafeArrayPutElement(*out, &i, &id[i]);
        return S_OK;
    }
    IFACEMETHODIMP get_BoundingRectangle(UiaRect *out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = {};
        const int at = find();
        if (action == -2 || (action >= 0 && at < 0))
            return S_OK;
        const RectF r = action == -1 ? ui->settingsRect : ui->controls[size_t(at)].rect;
        POINT p{};
        ClientToScreen(ui->win, &p);
        *out = {double(p.x) + r.X * ui->dpi, double(p.y) + r.Y * ui->dpi, double(r.Width) * ui->dpi, double(r.Height) * ui->dpi};
        return S_OK;
    }
    IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY **out) override {
        *out = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        const int at = find();
        if (at >= 0)
            focusControl(at);
        return S_OK;
    }
    IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        return give(-2, 0, out);
    }
    IFACEMETHODIMP ElementProviderFromPoint(double x, double y, IRawElementProviderFragment **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = nullptr;
        POINT p{LONG(x), LONG(y)};
        ScreenToClient(ui->win, &p);
        if (!settingsOpen() || !ui->settingsRect.Contains(float(p.x) / ui->dpi, float(p.y) / ui->dpi))
            return S_OK;
        const int i = atPoint(p.x, p.y);
        return i >= 0 ? give(ui->hits[size_t(i)].action, ui->hits[size_t(i)].index, out) : give(-1, 0, out);
    }
    IFACEMETHODIMP GetFocus(IRawElementProviderFragment **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *out = nullptr;
        return settingsOpen() && ui->kbFocus.action ? give(ui->kbFocus.action, ui->kbFocus.index, out) : S_OK;
    }

    IFACEMETHODIMP Invoke() override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        return activate();
    }
    IFACEMETHODIMP Toggle() override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        return activate();
    }
    IFACEMETHODIMP get_ToggleState(ToggleState *s) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *s = controlState(action, index) == 1 ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    IFACEMETHODIMP Select() override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        return controlState(action, index) == 1 ? S_OK : activate();
    }
    IFACEMETHODIMP AddToSelection() override { return Select(); }
    IFACEMETHODIMP RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    IFACEMETHODIMP get_IsSelected(BOOL *on) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *on = controlState(action, index) == 1;
        return S_OK;
    }
    IFACEMETHODIMP get_SelectionContainer(IRawElementProviderSimple **out) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        return give(-1, 0, out);
    }

    const SliderDef *slider() const { return action == ACT_SET_SLIDER ? &kSliders[index] : nullptr; }
    IFACEMETHODIMP SetValue(double v) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        if (find() < 0)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (auto *d = slider()) {
            setSliderValue(index, int(std::lround(v)));
            sendSetting(d->field);
        } else {
            ui->pickerH = std::clamp(float(v), 0.f, 359.5f);
            setPickedColor();
            commitBgColors();
        }
        return S_OK;
    }
    IFACEMETHODIMP get_Value(double *v) override {
        if (alive.expired())
            return UIA_E_ELEMENTNOTAVAILABLE;
        WindowScope scope(window);
        *v = slider() ? sliderValue(index) : double(ui->pickerH);
        return S_OK;
    }
    IFACEMETHODIMP get_IsReadOnly(BOOL *v) override {
        *v = FALSE;
        return S_OK;
    }
    IFACEMETHODIMP get_Maximum(double *v) override {
        *v = slider() ? slider()->hi : 359.5;
        return S_OK;
    }
    IFACEMETHODIMP get_Minimum(double *v) override {
        *v = slider() ? slider()->lo : 0;
        return S_OK;
    }
    IFACEMETHODIMP get_LargeChange(double *v) override {
        *v = slider() ? std::max(1, (slider()->hi - slider()->lo) / 10) : 36;
        return S_OK;
    }
    IFACEMETHODIMP get_SmallChange(double *v) override {
        *v = slider() ? 1 : 4;
        return S_OK;
    }
};

static LRESULT getObject(WPARAM w, LPARAM l) {
    if (long(l) != long(UiaRootObjectId) || !load())
        return 0;
    return returnProvider(ui->win, w, l, Make<Element>(-2, 0).Get());
}
static void raise(EVENTID id) {
    if (raiseEvent && ui->kbFocus.action)
        raiseEvent(Make<Element>(ui->kbFocus.action, ui->kbFocus.index).Get(), id);
}
static void focusChanged() { raise(UIA_AutomationFocusChangedEventId); }
static void dialogOpened() {
    if (raiseEvent)
        raiseEvent(Make<Element>(-1, 0).Get(), UIA_Window_WindowOpenedEventId);
}
} // namespace uia

#include "firewall.h"

#include <windows.h>
#include <netfw.h>

namespace
{
    std::wstring fullPath(const wchar_t* path)
    {
        wchar_t expanded[MAX_PATH * 2] = {}, full[MAX_PATH * 2] = {};
        ExpandEnvironmentStringsW(path, expanded, static_cast<DWORD>(std::size(expanded)));
        GetFullPathNameW(expanded, static_cast<DWORD>(std::size(full)), full, nullptr);
        GetLongPathNameW(full, full, static_cast<DWORD>(std::size(full)));
        return full;
    }

    Firewall::Verdict judge(INetFwPolicy2* policy, const std::wstring& program)
    {
        using Verdict = Firewall::Verdict;
        long profiles = 0;
        if (FAILED(policy->get_CurrentProfileTypes(&profiles)))
        {
            return Verdict::Unknown;
        }
        bool on = false;
        for (const NET_FW_PROFILE_TYPE2 profile : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC})
        {
            VARIANT_BOOL enabled = VARIANT_FALSE;
            on |= (profiles & profile) && SUCCEEDED(policy->get_FirewallEnabled(profile, &enabled)) && enabled;
        }
        if (!on)
        {
            return Verdict::Off;
        }
        INetFwRules* rules = nullptr;
        IUnknown* unknown = nullptr;
        IEnumVARIANT* list = nullptr;
        Verdict verdict = Verdict::Unknown;
        if (SUCCEEDED(policy->get_Rules(&rules)) && SUCCEEDED(rules->get__NewEnum(&unknown)) &&
            SUCCEEDED(unknown->QueryInterface(IID_PPV_ARGS(&list))))
        {
            verdict = Verdict::NoRule;
            const std::wstring wanted = fullPath(program.c_str());
            VARIANT item;
            VariantInit(&item);
            while (verdict != Verdict::Blocked && list->Next(1, &item, nullptr) == S_OK)
            {
                INetFwRule* rule = nullptr;
                if (item.vt == VT_DISPATCH && SUCCEEDED(item.pdispVal->QueryInterface(IID_PPV_ARGS(&rule))))
                {
                    BSTR application = nullptr;
                    VARIANT_BOOL enabled = VARIANT_FALSE;
                    NET_FW_RULE_DIRECTION direction = NET_FW_RULE_DIR_OUT;
                    NET_FW_ACTION action = NET_FW_ACTION_BLOCK;
                    long forProfiles = 0;
                    rule->get_ApplicationName(&application);
                    rule->get_Enabled(&enabled);
                    rule->get_Direction(&direction);
                    rule->get_Action(&action);
                    rule->get_Profiles(&forProfiles);
                    if (application && enabled && direction == NET_FW_RULE_DIR_IN && (forProfiles & profiles) &&
                        _wcsicmp(fullPath(application).c_str(), wanted.c_str()) == 0)
                    {
                        // A rule that blocks wins over one that allows.
                        verdict = action == NET_FW_ACTION_BLOCK ? Verdict::Blocked : Verdict::Allowed;
                    }
                    SysFreeString(application);
                    rule->Release();
                }
                VariantClear(&item);
            }
        }
        for (IUnknown* object : std::initializer_list<IUnknown*>{list, unknown, rules})
        {
            if (object)
            {
                object->Release();
            }
        }
        return verdict;
    }
}

Firewall::Verdict Firewall::check(const std::wstring& program)
{
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    Verdict verdict = Verdict::Unknown;
    INetFwPolicy2* policy = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy))))
    {
        verdict = judge(policy, program);
        policy->Release();
    }
    if (com)
    {
        CoUninitialize();
    }
    return verdict;
}

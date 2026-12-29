#pragma once
#include <atomic>
#include <memory>
#include <string>

// [Launcher] CheckUpdates: asks GitHub for the latest release of SacredBild+ while the settings window shows, in the
// background. Nothing about the player goes with it but what every web request has. Failing is silent: no internet, no news.
namespace UpdateCheck
{
    struct News
    {
        std::atomic<bool> ready = false;    // `version` is set and newer than this one
        std::wstring version;               // "0.6.5"
        bool test = false;                  // a test version (GitHub's pre-releases)
    };
    // `tests`: test versions count too.
    std::shared_ptr<News> start(bool tests);

    // The release's page in the browser.
    void open(const std::wstring& version);
}

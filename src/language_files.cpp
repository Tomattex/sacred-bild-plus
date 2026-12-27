#include "language_files.h"

#include "fmt.h"
#include "log.h"
#include "settings_cfg.h"
#include "ui/translate.h"

#include <shlobj.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <string_view>

namespace fs = std::filesystem;
using namespace std::string_view_literals;

namespace
{
    using LanguageFiles::Bytes;

    constexpr size_t kMaxTexts = 64 << 20;      // global.res is about 3 MB
    constexpr size_t kEntry = 16;
    // sound.pak: "SND", a version byte, the number of sounds; from 0x100 on {flags, offset, size} of each.
    constexpr uint32_t kSoundIndex = 0x100, kSoundEntry = 12;

    template <class T>
    T at(const Bytes& data, size_t offset)
    {
        T value;
        std::memcpy(&value, data.data() + offset, sizeof value);
        return value;
    }

    Bytes readFile(const fs::path& path, size_t limit = kMaxTexts)
    {
        std::error_code error;
        const uintmax_t size = fs::file_size(path, error);
        if (error || size > limit)
        {
            return {};
        }
        Bytes data(static_cast<size_t>(size));
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
        {
            return {};
        }
        return data;
    }

    struct Text
    {
        uint32_t id;
        uint32_t flags;
        std::wstring_view text;
    };

    std::vector<Text> texts(const Bytes& table)
    {
        std::vector<Text> out;
        uint32_t count = 0;
        if (!LanguageFiles::isTextTable(table, count))
        {
            return out;
        }
        out.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            const size_t entry = 4 + i * kEntry;
            out.push_back({at<uint32_t>(table, entry), at<uint32_t>(table, entry + 8),
                {reinterpret_cast<const wchar_t*>(table.data() + 4 + at<uint32_t>(table, entry + 4)),
                    at<uint32_t>(table, entry + 12) / sizeof(wchar_t)}});
        }
        return out;
    }

    // The conversions of a printf format, "ds" for "%d of %-8s": what the game has to hand it.
    std::wstring conversions(std::wstring_view text)
    {
        std::wstring out;
        for (size_t i = 0; i + 1 < text.size(); ++i)
        {
            if (text[i] != L'%')
            {
                continue;
            }
            size_t end = i + 1;
            while (end < text.size() && (iswdigit(text[end]) || text[end] == L'.' || text[end] == L'-' || text[end] == L'+'))
            {
                ++end;
            }
            if (end < text.size() && text[end] != L'%' && text[end] < 0x80 && iswalpha(text[end]))
            {
                out += text[end];
            }
            i = end;
        }
        return out;
    }

    bool sameName(const fs::path& path, std::wstring_view name)
    {
        return _wcsicmp(path.filename().c_str(), std::wstring(name).c_str()) == 0;
    }

    bool extension(const fs::path& path, const wchar_t* ext)
    {
        return _wcsicmp(path.extension().c_str(), ext) == 0;
    }

    std::wstring lower(std::wstring s)
    {
        std::ranges::transform(s, s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
        return s;
    }

    // "sp" -> "SP" if it is one of the game's codes, else empty.
    std::string knownCode(const std::wstring& name)
    {
        for (const LanguageFiles::Language& l : LanguageFiles::kLanguages)
        {
            if (name.size() == 2 && _wcsicmp(name.c_str(), std::wstring(l.code, l.code + 2).c_str()) == 0)
            {
                return l.code;
            }
        }
        return {};
    }

    std::wstring folderOf(const std::string& code)
    {
        return lower({code.begin(), code.end()});
    }

    uint32_t soundCount(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        char header[8] = {};
        uint32_t count = 0;
        if (file.read(header, sizeof header) && std::memcmp(header, "SND", 3) == 0)
        {
            std::memcpy(&count, header + 4, sizeof count);
        }
        return count;
    }

    // Unpacks an archive with the tar.exe of Windows 10 and later, which reads zip, 7z and rar too.
    bool unpack(const std::wstring& archive, std::wstring& folder)
    {
        wchar_t temp[MAX_PATH + 1] = {}, tar[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);
        // The 64-bit one: a 32-bit process sees SysWOW64 as System32, where there is none.
        GetWindowsDirectoryW(tar, MAX_PATH);
        const std::wstring exe = std::wstring(tar) + L"\\Sysnative\\tar.exe";
        folder = Fmt::format(L"{}SacredBild-language-{}-{}", std::wstring(temp), GetCurrentProcessId(), GetTickCount());
        std::error_code error;
        fs::create_directories(folder, error);
        const std::wstring program = GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES ? exe : L"tar.exe";
        std::wstring line = Fmt::format(L"\"{}\" -xf \"{}\" -C \"{}\"", program, archive, folder);
        STARTUPINFOW start{sizeof start};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process))
        {
            return false;
        }
        DWORD code = 1;
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        return code == 0;
    }

    // The files below a folder that may be a language's; not deep, a player may pick a whole drive.
    std::vector<fs::path> candidates(const fs::path& folder)
    {
        std::vector<fs::path> out;
        size_t seen = 0;
        std::error_code error;
        for (auto it = fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, error);
             !error && it != fs::recursive_directory_iterator() && ++seen < 20000; it.increment(error))
        {
            if (it.depth() >= 5)
            {
                it.disable_recursion_pending();
            }
            const fs::path& p = it->path();
            if (sameName(p, L"global.res") || extension(p, L".ttf") || extension(p, L".exe") ||
                (extension(p, L".pak") && lower(p.filename().wstring()).starts_with(L"sound")))
            {
                out.push_back(p);
            }
        }
        return out;
    }

    // The texts of an install or a download: those of the language its Settings.cfg asks for, else the exe's own, else any.
    void findTexts(const fs::path& folder, const std::vector<fs::path>& files, LanguageFiles::Pack& pack)
    {
        const auto settings = SettingsCfg::read((folder / L"Settings.cfg").wstring());
        const auto setting = settings.find(L"LANGUAGE");
        uint32_t count = 0;
        std::string folderCode;
        const auto take = [&](const fs::path& file)
        {
            pack.texts = readFile(file);
            folderCode = knownCode(file.parent_path().filename().wstring());
            return LanguageFiles::isTextTable(pack.texts, count);
        };
        bool found = false;
        for (const fs::path& f : files)
        {
            if (!found && setting != settings.end() && sameName(f, L"global.res") &&
                _wcsicmp(f.parent_path().filename().c_str(), setting->second.c_str()) == 0)
            {
                found = take(f);
            }
        }
        for (const fs::path& f : files)
        {
            if (!found && extension(f, L".exe"))
            {
                pack.texts = LanguageFiles::textsOfExe(f.wstring());
                folderCode.clear();
                found = LanguageFiles::isTextTable(pack.texts, count);
            }
        }
        for (const fs::path& f : files)
        {
            if (!found && sameName(f, L"global.res"))
            {
                found = take(f);
            }
        }
        if (!found)
        {
            pack.texts.clear();
            return;
        }
        // What the texts are written in, not the folder's name: translations often come as "us", to replace the English.
        pack.code = LanguageFiles::detect(pack.texts);
        if (pack.code.empty())
        {
            pack.code = folderCode;
        }
    }

    // Windows' own progress window.
    class Progress
    {
    public:
        explicit Progress(HWND owner)
        {
            m_com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
            if (SUCCEEDED(CoCreateInstance(CLSID_ProgressDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_dialog))))
            {
                m_dialog->SetTitle(L"SacredBild");
                m_dialog->SetLine(1, Ui::tr(L"Copying the voices..."), FALSE, nullptr);
                m_dialog->StartProgressDialog(owner, nullptr, PROGDLG_MODAL | PROGDLG_NOMINIMIZE, nullptr);
            }
        }
        ~Progress()
        {
            if (m_dialog)
            {
                m_dialog->StopProgressDialog();
                m_dialog->Release();
            }
            if (m_com)
            {
                CoUninitialize();
            }
        }
        Progress(const Progress&) = delete;
        Progress& operator=(const Progress&) = delete;

        // False if the user stopped it.
        bool step(uint64_t done, uint64_t total)
        {
            if (!m_dialog)
            {
                return true;
            }
            m_dialog->SetProgress64(done, total);
            return !m_dialog->HasUserCancelled();
        }

    private:
        IProgressDialog* m_dialog = nullptr;
        bool m_com = false;
    };

    // `language` with the sounds it lacks from `own`, appended: every sound keeps its number.
    bool mergeSpeech(const fs::path& language, const fs::path& own, const fs::path& target, HWND owner, std::wstring& error)
    {
        const uint32_t count = soundCount(language), ownCount = soundCount(own);
        if (!count)
        {
            error = Ui::trf(L"{} is not a sound file of Sacred.", language.wstring());
            return false;
        }
        if (count != ownCount)
        {
            error = Ui::trf(L"{} has {} sounds, the game's own has {}: they don't belong together.", language.wstring(), count,
                ownCount);
            return false;
        }
        const size_t indexSize = static_cast<size_t>(count) * kSoundEntry;
        Bytes index(indexSize), ownIndex(indexSize);
        std::ifstream in(language, std::ios::binary), ownIn(own, std::ios::binary);
        in.seekg(kSoundIndex);
        ownIn.seekg(kSoundIndex);
        if (!in.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(indexSize)) ||
            !ownIn.read(reinterpret_cast<char*>(ownIndex.data()), static_cast<std::streamsize>(indexSize)))
        {
            error = Ui::tr(L"The sound files end too early.");
            return false;
        }
        std::error_code failed;
        const uint64_t size = fs::file_size(language, failed);
        uint64_t total = size;
        for (size_t e = 0; e < indexSize; e += kSoundEntry)
        {
            total += at<uint32_t>(index, e + 8) == 0 ? at<uint32_t>(ownIndex, e + 8) : 0;
        }
        const auto space = fs::space(target.parent_path(), failed);
        if (!failed && space.available < total + (64u << 20))
        {
            error = Ui::trf(L"The voices need {} MB on the game's drive, and there are {} MB left.", total >> 20,
                space.available >> 20);
            return false;
        }
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        Progress progress(owner);
        std::vector<char> buffer(4 << 20);
        uint64_t written = 0;
        const auto copy = [&](std::ifstream& from, uint64_t offset, uint64_t bytes)
        {
            from.clear();
            from.seekg(static_cast<std::streamoff>(offset));
            while (bytes)
            {
                const auto part = static_cast<std::streamsize>(std::min<uint64_t>(bytes, buffer.size()));
                if (!from.read(buffer.data(), part) || !out.write(buffer.data(), part))
                {
                    error = Ui::trf(L"The voices couldn't be written to {}.", target.wstring());
                    return false;
                }
                bytes -= static_cast<uint64_t>(part);
                written += static_cast<uint64_t>(part);
                if (!progress.step(written, total))
                {
                    return false;
                }
            }
            return true;
        };
        if (!copy(in, 0, size))
        {
            return false;
        }
        for (size_t e = 0; e < indexSize; e += kSoundEntry)
        {
            const uint32_t bytes = at<uint32_t>(ownIndex, e + 8);
            if (at<uint32_t>(index, e + 8) != 0 || bytes == 0)
            {
                continue;
            }
            const auto offset = static_cast<uint32_t>(written);
            if (!copy(ownIn, at<uint32_t>(ownIndex, e + 4), bytes))
            {
                return false;
            }
            std::memcpy(index.data() + e, ownIndex.data() + e, 4);
            std::memcpy(index.data() + e + 4, &offset, 4);
            std::memcpy(index.data() + e + 8, &bytes, 4);
        }
        out.seekp(kSoundIndex);
        out.write(reinterpret_cast<const char*>(index.data()), static_cast<std::streamsize>(indexSize));
        out.close();
        if (!out)
        {
            error = Ui::trf(L"The voices couldn't be written to {}.", target.wstring());
            return false;
        }
        return true;
    }
}

std::wstring LanguageFiles::name(const std::string& code)
{
    for (const Language& l : kLanguages)
    {
        if (code == l.code)
        {
            return l.name;
        }
    }
    return {code.begin(), code.end()};
}

bool LanguageFiles::isTextTable(const Bytes& data, uint32_t& count)
{
    if (data.size() < 4)
    {
        return false;
    }
    count = at<uint32_t>(data, 0);
    if (count == 0 || count > (data.size() - 4) / kEntry)
    {
        return false;
    }
    uint32_t previous = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const size_t entry = 4 + i * kEntry;
        const uint32_t id = at<uint32_t>(data, entry);
        const uint64_t end = 4ull + at<uint32_t>(data, entry + 4) + at<uint32_t>(data, entry + 12);
        if ((i > 0 && id <= previous) || end > data.size())
        {
            return false;
        }
        previous = id;
    }
    return true;
}

LanguageFiles::Bytes LanguageFiles::textsOfExe(HMODULE exe)
{
    const HRSRC resource = FindResourceW(exe, MAKEINTRESOURCEW(107), L"BINARY");
    const HGLOBAL loaded = resource ? LoadResource(exe, resource) : nullptr;
    const auto* raw = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    if (!raw)
    {
        return {};
    }
    // Each uint16 is XORed with the one before it, the first with 0x45AD (the game's cTextTable_load).
    Bytes data(SizeofResource(exe, resource) & ~1u);
    uint16_t previous = 0x45AD;
    for (size_t i = 0; i < data.size(); i += 2)
    {
        uint16_t word;
        std::memcpy(&word, raw + i, 2);
        const auto plain = static_cast<uint16_t>(word ^ previous);
        std::memcpy(data.data() + i, &plain, 2);
        previous = word;
    }
    uint32_t count = 0;
    return isTextTable(data, count) ? data : Bytes{};
}

LanguageFiles::Bytes LanguageFiles::textsOfExe(const std::wstring& path)
{
    const HMODULE exe = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!exe)
    {
        return {};
    }
    Bytes data = textsOfExe(exe);
    FreeLibrary(exe);
    return data;
}

LanguageFiles::Merged LanguageFiles::merge(const Bytes& language, const Bytes& own)
{
    Merged merged;
    const std::vector<Text> a = ::texts(language), b = ::texts(own);
    if (a.empty() || b.empty())
    {
        merged.texts = language;
        return merged;
    }
    std::vector<Text> all;
    all.reserve(a.size() + b.size());
    for (size_t i = 0, j = 0; i < a.size() || j < b.size();)
    {
        if (j == b.size() || (i < a.size() && a[i].id < b[j].id))
        {
            all.push_back(a[i++]);
        }
        else if (i == a.size() || b[j].id < a[i].id)
        {
            all.push_back(b[j++]);
            ++merged.fromOwn;
        }
        else
        {
            // Texts nobody had written yet when the file was made are marked "+++EMPTY+++" (1.x has some of Underworld's).
            const auto empty = [](std::wstring_view text) { return text.starts_with(L"+++EMPTY+++") || text.find_first_not_of(L" \0"sv) == text.npos; };
            const bool unwritten = empty(a[i].text) && !empty(b[j].text);
            const bool fits = conversions(a[i].text) == conversions(b[j].text);
            all.push_back(fits && !unwritten ? a[i] : b[j]);
            merged.fromOwn += unwritten ? 1 : 0;
            merged.otherArguments += fits || unwritten ? 0 : 1;
            ++i;
            ++j;
        }
    }
    size_t size = 4 + all.size() * kEntry;
    for (const Text& t : all)
    {
        size += t.text.size() * sizeof(wchar_t);
    }
    merged.texts.resize(size);
    const auto put = [&](size_t offset, uint32_t value) { std::memcpy(merged.texts.data() + offset, &value, 4); };
    put(0, static_cast<uint32_t>(all.size()));
    size_t end = 4 + all.size() * kEntry;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto bytes = static_cast<uint32_t>(all[i].text.size() * sizeof(wchar_t));
        const size_t entry = 4 + i * kEntry;
        put(entry, all[i].id);
        put(entry + 4, static_cast<uint32_t>(end - 4));
        put(entry + 8, all[i].flags);
        put(entry + 12, bytes);
        std::memcpy(merged.texts.data() + end, all[i].text.data(), bytes);
        end += bytes;
    }
    return merged;
}

std::string LanguageFiles::detect(const Bytes& table)
{
    struct Words
    {
        const char* code;
        std::array<const wchar_t*, 5> words;
    };
    static constexpr Words kWords[] = {
        {"US", {L"the", L"and", L"you", L"have", L"this"}},
        {"DE", {L"der", L"und", L"ich", L"nicht", L"ein"}},
        {"FR", {L"les", L"vous", L"une", L"est", L"dans"}},
        {"SP", {L"los", L"que", L"una", L"el", L"est\u00E1"}},
        {"IT", {L"che", L"il", L"sono", L"questo", L"della"}},
        {"PL", {L"nie", L"si\u0119", L"jest", L"tego", L"mnie"}},
        {"HU", {L"hogy", L"nem", L"egy", L"az", L"\u00E9s"}},
        {"CZ", {L"\u017Ee", L"jsem", L"jste", L"kter\u00FD", L"je"}},
        // Ukrainian too: the game has no code of its own for it.
        {"RU", {L"\u043D\u0435", L"\u0447\u0442\u043E", L"\u044F", L"\u0449\u043E", L"\u043D\u0430"}},
    };
    std::map<std::wstring, int, std::less<>> counts;
    std::wstring word;
    size_t kana = 0;
    for (const Text& t : ::texts(table))
    {
        for (wchar_t c : t.text)
        {
            kana += c >= 0x3040 && c < 0x3100;
            if (iswalpha(c))
            {
                word += static_cast<wchar_t>(towlower(c));
                continue;
            }
            if (!word.empty() && word.size() <= 6)
            {
                ++counts[word];
            }
            word.clear();
        }
        word.clear();
    }
    if (kana > 1000)
    {
        return "JP";
    }
    int best = 0, second = 0;
    std::string code;
    for (const Words& l : kWords)
    {
        int sum = 0;
        for (const wchar_t* w : l.words)
        {
            const auto found = counts.find(w);
            sum += found != counts.end() ? found->second : 0;
        }
        if (sum > best)
        {
            second = std::exchange(best, sum);
            code = l.code;
        }
        else
        {
            second = std::max(second, sum);
        }
    }
    return best >= 50 && best > second + second / 2 ? code : std::string();
}

std::wstring LanguageFiles::letters(const Bytes& table)
{
    constexpr int kOften = 30;      // the English texts have a few names with accents
    std::map<wchar_t, int> counts;
    for (const Text& t : ::texts(table))
    {
        for (wchar_t c : t.text)
        {
            if (c > 0x7E && (iswalpha(c) || c == 0xBF || c == 0xA1))
            {
                ++counts[c];
            }
        }
    }
    std::wstring out;
    for (const auto& [letter, count] : counts)
    {
        if (count >= kOften)
        {
            out += letter;
        }
    }
    return out;
}

bool LanguageFiles::find(const std::wstring& path, Pack& pack, std::wstring& error)
{
    pack = {};
    std::error_code failed;
    fs::path folder = path;
    std::vector<fs::path> files;
    if (!fs::is_directory(folder, failed))
    {
        if (extension(folder, L".zip") || extension(folder, L".7z") || extension(folder, L".rar"))
        {
            if (!unpack(path, pack.temporary))
            {
                error = Ui::trf(L"{} couldn't be unpacked. Unpack it yourself and pick its folder.", path);
                discard(pack);
                return false;
            }
            folder = pack.temporary;
        }
        else if (extension(folder, L".exe"))
        {
            folder = folder.parent_path();
        }
        else
        {
            files.push_back(folder);
            folder = folder.parent_path();
        }
    }
    if (files.empty())
    {
        files = candidates(folder);
    }
    findTexts(folder, files, pack);
    for (const fs::path& f : files)
    {
        // The language's own if the folder has both.
        if (extension(f, L".pak") && soundCount(f) && (pack.speech.empty() || lower(f.filename().wstring()) != L"sound.pak"))
        {
            pack.speech = f.wstring();
        }
        else if (extension(f, L".ttf"))
        {
            pack.fonts.push_back(f.wstring());
        }
    }
    if (pack.texts.empty() && pack.speech.empty())
    {
        error = Ui::trf(L"There are no texts (global.res) and no voices (sound.pak) of Sacred in {}.", path);
        discard(pack);
        return false;
    }
    return true;
}

void LanguageFiles::discard(Pack& pack)
{
    if (!pack.temporary.empty())
    {
        std::error_code error;
        fs::remove_all(pack.temporary, error);
    }
    pack = {};
}

bool LanguageFiles::install(const Pack& pack, const std::wstring& gameDir, const std::string& code, HWND owner,
    std::wstring& error)
{
    error.clear();
    const fs::path game = gameDir, folder = game / L"scripts" / folderOf(code);
    std::error_code failed;
    // The voices first: they take the longest and can be stopped, and then nothing has changed.
    const fs::path speech = game / L"PAK" / (L"sound." + folderOf(code) + L".pak"), part = fs::path(speech) += L".part";
    if (!pack.speech.empty())
    {
        if (!mergeSpeech(pack.speech, game / L"PAK" / L"sound.pak", part, owner, error))
        {
            fs::remove(part, failed);
            return false;
        }
        fs::rename(part, speech, failed);
        if (failed)
        {
            fs::remove(part, failed);
            error = Ui::trf(L"{} couldn't be replaced. Is the game running?", speech.wstring());
            return false;
        }
        LOG("Language files: voices for {} written", code);
    }
    if (!pack.texts.empty())
    {
        fs::create_directories(folder, failed);
        const fs::path target = folder / L"global.res", backup = folder / L"global.res.sacredbild-backup";
        if (fs::exists(target, failed) && !fs::exists(backup, failed) && readFile(target) != pack.texts)
        {
            fs::copy_file(target, backup, failed);
        }
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(pack.texts.data()), static_cast<std::streamsize>(pack.texts.size()));
        out.close();
        if (!out)
        {
            error = Ui::trf(L"The texts couldn't be written to {}.", target.wstring());
            return false;
        }
        for (const std::wstring& font : pack.fonts)
        {
            // Only one that differs from the game's of that name, which is there anyway.
            const fs::path file = fs::path(font).filename();
            const Bytes data = readFile(font, 8 << 20);
            if (!data.empty() && data != readFile(game / L"font" / file, 8 << 20))
            {
                fs::create_directories(folder / L"font", failed);
                fs::copy_file(font, folder / L"font" / file, fs::copy_options::overwrite_existing, failed);
            }
        }
        LOG("Language files: texts for {} written", code);
    }
    return true;
}

std::vector<LanguageFiles::Installed> LanguageFiles::installed(const std::wstring& gameDir)
{
    std::vector<Installed> out;
    for (const Language& l : kLanguages)
    {
        const std::wstring folder = folderOf(l.code);
        const Bytes data = readFile(fs::path(gameDir) / L"scripts" / folder / L"global.res");
        uint32_t count = 0;
        Installed i{l.code, isTextTable(data, count), soundCount(fs::path(gameDir) / L"PAK" / (L"sound." + folder + L".pak")) > 0, {}};
        if (i.texts)
        {
            i.language = detect(data);
        }
        if (i.texts || i.speech)
        {
            out.push_back(std::move(i));
        }
    }
    return out;
}

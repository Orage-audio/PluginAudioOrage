#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <mutex>
#include <map>
#include <vector>

#if JUCE_WINDOWS
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <winhttp.h>
  #include <shellapi.h>
  #pragma comment(lib, "winhttp.lib")
  #pragma comment(lib, "shell32.lib")
#endif

//==============================================================================
// OrageUpdateChecker — Modulo condiviso di controllo aggiornamenti & 1-clic update
//
// Caratteristiche:
//  - Zero impatto sull'audio thread (gira solo nella GUI su thread dedicato).
//  - Zero dipendenze esterne (usa WinHTTP nativo di Windows).
//  - Cache per processo: interroga GitHub Pages al massimo 1 volta per sessione.
//  - Chiusura sicura: chiude subito l'handle WinHTTP nel distruttore (< 5 ms),
//    zero crash allo scaricamento della DLL in Ableton Live / DAW.
//  - Stile Orage Audio: invisibile se aggiornato/offline; pillola ambra discreta
//    nell'header quando e disponibile una nuova versione.
//  - Al clic scarica OrageAudio-Bundle-Installer.exe in %TEMP% e lo lancia gia
//    pre-selezionato solo su questo plugin (--select=<vst3Name>).
//==============================================================================
namespace OrageUpdate
{
    static constexpr const char* kManifestHost    = "orage-audio.github.io";
    static constexpr const char* kManifestPath    = "/PluginAudioOrage/bundle_manifest.json";
    static constexpr const char* kSiteBasePath    = "/PluginAudioOrage/";
    static constexpr const char* kFallbackSiteUrl = "https://orage-audio.github.io/PluginAudioOrage/#installer";

    struct ReleaseInfo
    {
        bool checked = false;
        bool updateAvailable = false;
        juce::String latestVersion;
        juce::String vst3Name;
        juce::String installerRelativeUrl;
        juce::String summary;
    };

    inline std::vector<int> parseSemVer(const juce::String& v)
    {
        std::vector<int> parts;
        auto cleaned = v.trim();
        if (cleaned.startsWithIgnoreCase("v"))
            cleaned = cleaned.substring(1);

        auto tokens = juce::StringArray::fromTokens(cleaned, ".", "");
        for (int i = 0; i < tokens.size(); ++i)
            parts.push_back(tokens[i].getIntValue());

        while (parts.size() < 3)
            parts.push_back(0);
        return parts;
    }

    inline bool isRemoteNewer(const juce::String& currentVer, const juce::String& remoteVer)
    {
        if (remoteVer.trim().isEmpty())
            return false;

        auto c = parseSemVer(currentVer);
        auto r = parseSemVer(remoteVer);
        const size_t n = juce::jmax(c.size(), r.size());
        for (size_t i = 0; i < n; ++i)
        {
            int cv = (i < c.size()) ? c[i] : 0;
            int rv = (i < r.size()) ? r[i] : 0;
            if (rv != cv)
                return rv > cv;
        }
        return false;
    }

    inline std::mutex& getCacheMutex()
    {
        static std::mutex m;
        return m;
    }

    inline std::map<juce::String, ReleaseInfo>& getSessionCache()
    {
        static std::map<juce::String, ReleaseInfo> cache;
        return cache;
    }

    inline ReleaseInfo parseManifestForPlugin(const juce::String& jsonText,
                                              const juce::String& pluginId,
                                              const juce::String& currentVersion,
                                              const juce::String& fallbackVst3Name)
    {
        ReleaseInfo info;
        info.checked = true;
        info.vst3Name = fallbackVst3Name;
        info.installerRelativeUrl = "download/OrageAudio-Bundle-Installer.exe";

        auto parsed = juce::JSON::parse(jsonText);
        if (!parsed.isObject())
            return info;

        if (auto* root = parsed.getDynamicObject())
        {
            auto dlProp = root->getProperty("installerDownloadUrl").toString().trim();
            if (dlProp.isNotEmpty())
                info.installerRelativeUrl = dlProp;

            auto pluginsVar = root->getProperty("plugins");
            if (auto* arr = pluginsVar.getArray())
            {
                for (const auto& item : *arr)
                {
                    if (auto* obj = item.getDynamicObject())
                    {
                        auto id = obj->getProperty("id").toString().trim();
                        if (id.equalsIgnoreCase(pluginId))
                        {
                            info.latestVersion = obj->getProperty("version").toString().trim();
                            auto vst = obj->getProperty("vst3Name").toString().trim();
                            if (vst.isNotEmpty())
                                info.vst3Name = vst;
                            info.summary = obj->getProperty("tagline").toString().trim();
                            info.updateAvailable = isRemoteNewer(currentVersion, info.latestVersion);
                            break;
                        }
                    }
                }
            }
        }
        return info;
    }

#if JUCE_WINDOWS
    struct ActiveWinHttpHandles
    {
        std::mutex mtx;
        HINTERNET session = nullptr;
        HINTERNET connect = nullptr;
        HINTERNET request = nullptr;
        std::atomic<bool> cancelled { false };

        void abortAll()
        {
            cancelled.store(true);
            std::lock_guard<std::mutex> lock(mtx);
            if (request) { WinHttpCloseHandle(request); request = nullptr; }
            if (connect) { WinHttpCloseHandle(connect); connect = nullptr; }
            if (session) { WinHttpCloseHandle(session); session = nullptr; }
        }

        void closeAll()
        {
            std::lock_guard<std::mutex> lock(mtx);
            if (request) { WinHttpCloseHandle(request); request = nullptr; }
            if (connect) { WinHttpCloseHandle(connect); connect = nullptr; }
            if (session) { WinHttpCloseHandle(session); session = nullptr; }
        }
    };

    inline bool httpGetStringWin(const juce::String& host,
                                 const juce::String& path,
                                 juce::String& outBody,
                                 ActiveWinHttpHandles& handles,
                                 int timeoutMs = 3500)
    {
        if (handles.cancelled.load())
            return false;

        HINTERNET hSession = WinHttpOpen(L"OrageAudioUpdater/2.1",
                                         WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return false;
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hSession); return false; }
            handles.session = hSession;
        }

        WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

        std::wstring wHost = host.toWideCharPointer();
        HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) { handles.closeAll(); return false; }
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hConnect); handles.closeAll(); return false; }
            handles.connect = hConnect;
        }

        std::wstring wPath = path.toWideCharPointer();
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (!hRequest) { handles.closeAll(); return false; }
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hRequest); handles.closeAll(); return false; }
            handles.request = hRequest;
        }

        bool ok = false;
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr))
        {
            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            if (WinHttpQueryHeaders(hRequest,
                                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX,
                                    &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX) &&
                statusCode == 200)
            {
                juce::MemoryBlock mb;
                char buf[8192];
                DWORD bytesRead = 0;
                while (!handles.cancelled.load() &&
                       WinHttpReadData(hRequest, buf, sizeof(buf), &bytesRead) &&
                       bytesRead > 0)
                {
                    mb.append(buf, bytesRead);
                    if (mb.getSize() > 512 * 1024)
                        break;
                }
                if (!handles.cancelled.load() && mb.getSize() > 0)
                {
                    outBody = juce::String::fromUTF8(static_cast<const char*>(mb.getData()),
                                                     static_cast<int>(mb.getSize()));
                    ok = true;
                }
            }
        }

        handles.closeAll();
        return ok;
    }

    inline bool httpDownloadFileWin(const juce::String& host,
                                    const juce::String& path,
                                    const juce::File& targetFile,
                                    ActiveWinHttpHandles& handles,
                                    const std::function<void(int)>& onProgressPct)
    {
        if (handles.cancelled.load())
            return false;

        HINTERNET hSession = WinHttpOpen(L"OrageAudioUpdater/2.1",
                                         WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return false;
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hSession); return false; }
            handles.session = hSession;
        }

        WinHttpSetTimeouts(hSession, 8000, 8000, 15000, 20000);

        std::wstring wHost = host.toWideCharPointer();
        HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) { handles.closeAll(); return false; }
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hConnect); handles.closeAll(); return false; }
            handles.connect = hConnect;
        }

        std::wstring wPath = path.toWideCharPointer();
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (!hRequest) { handles.closeAll(); return false; }
        {
            std::lock_guard<std::mutex> lock(handles.mtx);
            if (handles.cancelled.load()) { WinHttpCloseHandle(hRequest); handles.closeAll(); return false; }
            handles.request = hRequest;
        }

        bool ok = false;
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr))
        {
            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            if (WinHttpQueryHeaders(hRequest,
                                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX,
                                    &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX) &&
                statusCode == 200)
            {
                DWORD contentLength = 0;
                DWORD clSize = sizeof(contentLength);
                WinHttpQueryHeaders(hRequest,
                                    WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX,
                                    &contentLength, &clSize, WINHTTP_NO_HEADER_INDEX);

                targetFile.deleteFile();
                if (auto outStream = targetFile.createOutputStream())
                {
                    char buf[32768];
                    DWORD bytesRead = 0;
                    int64_t totalWritten = 0;
                    int lastReportedPct = -1;

                    while (!handles.cancelled.load() &&
                           WinHttpReadData(hRequest, buf, sizeof(buf), &bytesRead) &&
                           bytesRead > 0)
                    {
                        if (!outStream->write(buf, bytesRead))
                            break;
                        totalWritten += static_cast<int64_t>(bytesRead);

                        if (contentLength > 0 && onProgressPct)
                        {
                            int pct = juce::jlimit(0, 99, static_cast<int>((totalWritten * 100) / contentLength));
                            if (pct != lastReportedPct)
                            {
                                lastReportedPct = pct;
                                onProgressPct(pct);
                            }
                        }
                    }

                    outStream->flush();
                    outStream.reset();

                    // Sanity check: installer is always > 1 MB
                    if (!handles.cancelled.load() && totalWritten > 1024 * 1024)
                    {
                        if (onProgressPct) onProgressPct(100);
                        ok = true;
                    }
                    else
                    {
                        targetFile.deleteFile();
                    }
                }
            }
        }

        handles.closeAll();
        return ok;
    }
#endif

    //==========================================================================
    // OrageUpdateBadge — Pillola discreta in stile Orage per l'header dei plugin
    //==========================================================================
    class OrageUpdateBadge : public juce::Component,
                             public juce::SettableTooltipClient
    {
    public:
        OrageUpdateBadge(juce::String pluginIdIn,
                         juce::String currentVersionIn,
                         juce::String vst3NameIn)
            : pluginId(std::move(pluginIdIn)),
              currentVersion(std::move(currentVersionIn)),
              vst3Name(std::move(vst3NameIn))
        {
            setVisible(false);
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            startCheckAsync();
        }

        ~OrageUpdateBadge() override
        {
           #if JUCE_WINDOWS
            httpHandles.abortAll();
           #endif
            if (workerThread && workerThread->isThreadRunning())
                workerThread->stopThread(1500);
        }

        void paint(juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced(0.5f);
            if (b.isEmpty()) return;

            const bool isDone = (state == State::Launched);
            const bool isErr  = (state == State::Failed);
            const juce::Colour accent = isDone ? juce::Colour(0xff22C55E)
                                      : isErr  ? juce::Colour(0xffEF4444)
                                               : juce::Colour(0xffD99B32);

            juce::Colour bg = juce::Colour(0xff141417);
            if (hovered && state != State::Downloading)
                bg = juce::Colour(0xff1E1E24);

            g.setColour(bg);
            g.fillRoundedRectangle(b, 4.0f);

            // Optional progress fill during download
            if (state == State::Downloading && downloadPct > 0)
            {
                auto progRect = b.withWidth(b.getWidth() * (juce::jlimit(0, 100, downloadPct) / 100.0f));
                g.setColour(accent.withAlpha(0.24f));
                g.fillRoundedRectangle(progRect, 4.0f);
            }

            g.setColour(accent.withAlpha(hovered ? 0.95f : 0.65f));
            g.drawRoundedRectangle(b, 4.0f, 1.0f);

            // Functional LED dot
            const float ledSize = 6.0f;
            const float ledX = b.getX() + 7.0f;
            const float ledY = b.getCentreY() - ledSize * 0.5f;
            g.setColour(accent);
            g.fillEllipse(ledX, ledY, ledSize, ledSize);

            // Crisp text
            juce::String label;
            switch (state)
            {
                case State::Available:
                    label = "AGGIORNA v" + releaseInfo.latestVersion;
                    break;
                case State::Downloading:
                    label = "SCARICO " + juce::String(downloadPct) + "%";
                    break;
                case State::Launched:
                    label = "INSTALLER AVVIATO";
                    break;
                case State::Failed:
                    label = "APRI DOWNLOAD";
                    break;
                default:
                    return;
            }

            g.setColour(juce::Colour(0xffF2F4F8));
           #if JUCE_MAJOR_VERSION >= 8
            g.setFont(juce::Font(juce::FontOptions("Montserrat", 10.0f, juce::Font::bold)));
           #else
            g.setFont(juce::Font("Montserrat", 10.0f, juce::Font::bold));
           #endif
            auto textArea = b.withTrimmedLeft(17.0f).withTrimmedRight(6.0f);
            g.drawText(label, textArea, juce::Justification::centred, false);
        }

        void mouseEnter(const juce::MouseEvent&) override
        {
            hovered = true;
            repaint();
        }

        void mouseExit(const juce::MouseEvent&) override
        {
            hovered = false;
            repaint();
        }

        void mouseUp(const juce::MouseEvent& e) override
        {
            if (!getLocalBounds().contains(e.getPosition()))
                return;

            if (state == State::Available)
            {
                startDownloadAndLaunch();
            }
            else if (state == State::Failed || state == State::Launched)
            {
                juce::URL(kFallbackSiteUrl).launchInDefaultBrowser();
            }
        }

    private:
        enum class State { Hidden, Available, Downloading, Launched, Failed };

        class Worker : public juce::Thread
        {
        public:
            explicit Worker(std::function<void()> fn) : juce::Thread("OrageUpdateWorker"), job(std::move(fn)) {}
            void run() override { if (job) job(); }
        private:
            std::function<void()> job;
        };

        void startCheckAsync()
        {
            // Check session cache first
            {
                std::lock_guard<std::mutex> lock(getCacheMutex());
                auto it = getSessionCache().find(pluginId.toLowerCase());
                if (it != getSessionCache().end() && it->second.checked)
                {
                    applyReleaseInfo(it->second);
                    return;
                }
            }

           #if JUCE_WINDOWS
            juce::Component::SafePointer<OrageUpdateBadge> safeThis(this);
            auto idCopy  = pluginId;
            auto verCopy = currentVersion;
            auto vstCopy = vst3Name;

            workerThread.reset(new Worker([this, safeThis, idCopy, verCopy, vstCopy]()
            {
                juce::String body;
                if (!httpGetStringWin(kManifestHost, kManifestPath, body, httpHandles, 3500))
                    return;

                auto info = parseManifestForPlugin(body, idCopy, verCopy, vstCopy);
                {
                    std::lock_guard<std::mutex> lock(getCacheMutex());
                    getSessionCache()[idCopy.toLowerCase()] = info;
                }

                juce::MessageManager::callAsync([safeThis, info]()
                {
                    if (safeThis != nullptr)
                        safeThis->applyReleaseInfo(info);
                });
            }));
            workerThread->startThread(juce::Thread::Priority::low);
           #endif
        }

        void applyReleaseInfo(const ReleaseInfo& info)
        {
            releaseInfo = info;
            if (info.updateAvailable)
            {
                state = State::Available;
                juce::String tip = "Nuova versione disponibile: v" + info.latestVersion
                                 + " (attuale v" + currentVersion + "). Clicca per scaricare e aggiornare solo questo plugin.";
                if (info.summary.isNotEmpty())
                    tip += "\n" + info.summary;
                setTooltip(tip);
                setVisible(true);
                repaint();
            }
            else
            {
                state = State::Hidden;
                setVisible(false);
            }
        }

        void startDownloadAndLaunch()
        {
           #if JUCE_WINDOWS
            if (workerThread && workerThread->isThreadRunning())
                return;

            state = State::Downloading;
            downloadPct = 0;
            repaint();

            juce::Component::SafePointer<OrageUpdateBadge> safeThis(this);
            juce::String relPath = releaseInfo.installerRelativeUrl.trim();
            if (relPath.isEmpty())
                relPath = "download/OrageAudio-Bundle-Installer.exe";

            juce::String fullPath = relPath.startsWith("/")
                ? relPath
                : (juce::String(kSiteBasePath) + relPath);
            juce::String targetVst = releaseInfo.vst3Name.isNotEmpty() ? releaseInfo.vst3Name : vst3Name;
            juce::String targetVer = releaseInfo.latestVersion;

            workerThread.reset(new Worker([this, safeThis, fullPath, targetVst, targetVer]()
            {
                auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
                auto destExe = tempDir.getChildFile("OrageAudio-Bundle-Installer-" + targetVer + ".exe");

                bool ok = httpDownloadFileWin(kManifestHost, fullPath, destExe, httpHandles,
                    [safeThis](int pct)
                    {
                        juce::MessageManager::callAsync([safeThis, pct]()
                        {
                            if (safeThis != nullptr)
                            {
                                safeThis->downloadPct = pct;
                                safeThis->repaint();
                            }
                        });
                    });

                if (ok && destExe.existsAsFile())
                {
                    juce::String args = "\"--select=" + targetVst + "\"";
                    std::wstring wExe  = destExe.getFullPathName().toWideCharPointer();
                    std::wstring wArgs = args.toWideCharPointer();
                    HINSTANCE res = ShellExecuteW(nullptr, L"open", wExe.c_str(), wArgs.c_str(), nullptr, SW_SHOWNORMAL);
                    bool launched = (reinterpret_cast<intptr_t>(res) > 32);

                    juce::MessageManager::callAsync([safeThis, launched]()
                    {
                        if (safeThis != nullptr)
                        {
                            safeThis->state = launched ? State::Launched : State::Failed;
                            safeThis->setTooltip(launched
                                ? "Installer avviato con questo plugin gia pre-selezionato."
                                : "Impossibile avviare l'installer: clicca per aprire la pagina di download.");
                            safeThis->repaint();
                        }
                    });
                }
                else
                {
                    juce::MessageManager::callAsync([safeThis]()
                    {
                        if (safeThis != nullptr)
                        {
                            safeThis->state = State::Failed;
                            safeThis->setTooltip("Download non riuscito: clicca per aprire la pagina di download.");
                            safeThis->repaint();
                        }
                    });
                }
            }));
            workerThread->startThread(juce::Thread::Priority::normal);
           #else
            juce::URL(kFallbackSiteUrl).launchInDefaultBrowser();
           #endif
        }

        juce::String pluginId;
        juce::String currentVersion;
        juce::String vst3Name;
        ReleaseInfo releaseInfo;
        State state = State::Hidden;
        int downloadPct = 0;
        bool hovered = false;

       #if JUCE_WINDOWS
        ActiveWinHttpHandles httpHandles;
       #endif
        std::unique_ptr<Worker> workerThread;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OrageUpdateBadge)
    };
}

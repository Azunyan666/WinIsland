#include "media.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include <string>
#include <thread>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#pragma comment(lib, "windowsapp.lib")

namespace mi {

void StartMediaWatcher(HWND owner, UINT message, std::atomic<bool>& busy,
                       const std::atomic<bool>& shuttingDown) {
    std::thread([owner, message, &busy, &shuttingDown]() {
        std::wstring previousTitle;
        std::wstring previousArtist;
        std::wstring previousAlbum;
        std::wstring previousSource;
        bool previousSession = false;
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            using namespace winrt::Windows::Media::Control;
            GlobalSystemMediaTransportControlsSessionManager manager{ nullptr };
            while (!shuttingDown) {
                auto* snapshot = new MediaSnapshot;
                try {
                    if (!manager) {
                        manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
                    }
                    auto session = manager.GetCurrentSession();
                    if (session) {
                        auto properties = session.TryGetMediaPropertiesAsync().get();
                        snapshot->title = properties.Title().c_str();
                        snapshot->artist = properties.Artist().c_str();
                        snapshot->album = properties.AlbumTitle().c_str();
                        snapshot->source = session.SourceAppUserModelId().c_str();
                        snapshot->playing = session.GetPlaybackInfo().PlaybackStatus() ==
                            GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                        snapshot->trackChanged = !previousSession ||
                            snapshot->title != previousTitle ||
                            snapshot->artist != previousArtist ||
                            snapshot->album != previousAlbum ||
                            snapshot->source != previousSource;
                        if (snapshot->trackChanged) {
                            auto thumbnail = properties.Thumbnail();
                            if (thumbnail) {
                                auto stream = thumbnail.OpenReadAsync().get();
                                const uint64_t size = stream.Size();
                                if (size > 0 && size <= 2 * 1024 * 1024) {
                                    winrt::Windows::Storage::Streams::DataReader reader(
                                        stream.GetInputStreamAt(0));
                                    const uint32_t byteCount = static_cast<uint32_t>(size);
                                    reader.LoadAsync(byteCount).get();
                                    snapshot->artwork.resize(byteCount);
                                    reader.ReadBytes(snapshot->artwork);
                                }
                            }
                        }
                        previousSession = true;
                        previousTitle = snapshot->title;
                        previousArtist = snapshot->artist;
                        previousAlbum = snapshot->album;
                        previousSource = snapshot->source;
                    } else {
                        snapshot->trackChanged = previousSession;
                        previousSession = false;
                        previousTitle.clear();
                        previousArtist.clear();
                        previousAlbum.clear();
                        previousSource.clear();
                    }
                } catch (...) {
                    manager = nullptr;
                }
                if (shuttingDown || !owner ||
                    !PostMessageW(owner, message, 0, reinterpret_cast<LPARAM>(snapshot))) {
                    delete snapshot;
                    break;
                }
                Sleep(1500);
            }
            manager = nullptr;
            winrt::uninit_apartment();
        } catch (...) {
            try { winrt::uninit_apartment(); } catch (...) {}
        }
        busy = false;
    }).detach();
}

void SendMediaCommand(int command) {
    std::thread([command]() {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            using namespace winrt::Windows::Media::Control;
            auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            auto session = manager.GetCurrentSession();
            if (session) {
                if (command == 0) session.TrySkipPreviousAsync().get();
                else if (command == 1) session.TryTogglePlayPauseAsync().get();
                else if (command == 2) session.TrySkipNextAsync().get();
            }
            session = nullptr;
            manager = nullptr;
            winrt::uninit_apartment();
        } catch (...) {
            try { winrt::uninit_apartment(); } catch (...) {}
        }
    }).detach();
}

}  // namespace mi

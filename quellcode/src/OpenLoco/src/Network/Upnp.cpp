#include "Upnp.h"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Ui/WindowManager.h"
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// clang-format off
#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    // winsock2 before windows.h; no WIN32_LEAN_AND_MEAN, natupnp.h needs the OLE types.
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #include <ole2.h>
    #include <natupnp.h>
    #pragma comment(lib, "ole32.lib")
    #pragma comment(lib, "oleaut32.lib")
#endif
// clang-format on

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Network::Upnp
{
    struct Report
    {
        bool warning;
        std::string line;
    };

    static std::mutex _mutex;
    static State _state = State::off;
    static uint16_t _port = 0;
    static std::vector<Report> _reports;
    static bool _announce = false;
    // A std::thread that is still joinable when it is destroyed ends the program. The game
    // can quit while the router is still being asked; then let the thread run out on its own.
    struct Worker
    {
        std::thread thread;
        ~Worker()
        {
            if (thread.joinable())
            {
                thread.detach();
            }
        }
    };
    static Worker _worker;

    static void report(State state, bool warning, std::string line)
    {
        std::lock_guard lock(_mutex);
        _state = state;
        _reports.push_back(Report{ warning, std::move(line) });
        _announce = true;
    }

    State getState()
    {
        std::lock_guard lock(_mutex);
        return _state;
    }

#ifdef _WIN32
    // The address the router has to forward to: the one this machine uses towards the
    // internet. Connecting a UDP socket sends nothing, it only picks the route.
    static std::string findLocalAddress()
    {
        SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s == INVALID_SOCKET)
        {
            return {};
        }
        sockaddr_in target{};
        target.sin_family = AF_INET;
        target.sin_port = htons(53);
        inet_pton(AF_INET, "8.8.8.8", &target.sin_addr);
        std::string result;
        if (::connect(s, reinterpret_cast<sockaddr*>(&target), sizeof(target)) == 0)
        {
            sockaddr_in local{};
            int len = sizeof(local);
            if (::getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0)
            {
                char text[INET_ADDRSTRLEN]{};
                if (inet_ntop(AF_INET, &local.sin_addr, text, sizeof(text)) != nullptr)
                {
                    result = text;
                }
            }
        }
        ::closesocket(s);
        return result;
    }

    // Runs COM on its own thread. 'add' false removes the mapping again.
    static bool changeMapping(uint16_t port, bool add, const std::string& localAddress, std::string& error)
    {
        const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool ok = false;
        IUPnPNAT* nat = nullptr;
        IStaticPortMappingCollection* mappings = nullptr;
        BSTR protocol = SysAllocString(L"UDP");
        BSTR description = SysAllocString(L"OpenLoco Netplay");
        std::wstring wideAddress(localAddress.begin(), localAddress.end());
        BSTR client = SysAllocString(wideAddress.c_str());

        HRESULT hr = CoCreateInstance(__uuidof(UPnPNAT), nullptr, CLSCTX_ALL, __uuidof(IUPnPNAT), reinterpret_cast<void**>(&nat));
        if (FAILED(hr) || nat == nullptr)
        {
            error = "UPnP service of Windows not available";
        }
        else
        {
            // Searches the network for the router; null when none answers (UPnP switched off
            // in the router, or no router at all).
            hr = nat->get_StaticPortMappingCollection(&mappings);
            if (FAILED(hr) || mappings == nullptr)
            {
                error = "the router does not answer UPnP (switched off there?)";
            }
            else if (add)
            {
                IStaticPortMapping* mapping = nullptr;
                hr = mappings->Add(port, protocol, port, client, VARIANT_TRUE, description, &mapping);
                if (SUCCEEDED(hr) && mapping != nullptr)
                {
                    mapping->Release();
                    ok = true;
                }
                else
                {
                    error = "the router refused the mapping (hr=" + std::to_string(static_cast<long>(hr)) + ")";
                }
            }
            else
            {
                hr = mappings->Remove(port, protocol);
                ok = SUCCEEDED(hr);
            }
        }

        if (mappings != nullptr)
        {
            mappings->Release();
        }
        if (nat != nullptr)
        {
            nat->Release();
        }
        SysFreeString(protocol);
        SysFreeString(description);
        SysFreeString(client);
        if (SUCCEEDED(init))
        {
            CoUninitialize();
        }
        return ok;
    }

    static void openWorker(uint16_t port)
    {
        const auto address = findLocalAddress();
        if (address.empty())
        {
            report(State::failed, true, "UPNP: failed - no local network address found");
            return;
        }
        std::string error;
        if (changeMapping(port, true, address, error))
        {
            report(State::open, false, "UPNP: router forwards UDP " + std::to_string(port) + " to " + address);
        }
        else
        {
            report(State::failed, true, "UPNP: failed - " + error);
        }
    }
#endif

    void open(uint16_t port)
    {
        if (_worker.thread.joinable())
        {
            _worker.thread.join();
        }
        {
            std::lock_guard lock(_mutex);
            if ((_state == State::open || _state == State::working) && _port == port)
            {
                return;
            }
            _state = State::working;
            _port = port;
        }
#ifdef _WIN32
        Logging::info("UPNP: asking the router to forward UDP {}", port);
        _worker.thread = std::thread(openWorker, port);
#else
        report(State::failed, true, "UPNP: not available on this platform");
#endif
    }

    void close()
    {
        if (_worker.thread.joinable())
        {
            _worker.thread.join();
        }
        uint16_t port = 0;
        {
            std::lock_guard lock(_mutex);
            if (_state != State::open)
            {
                _state = State::off;
                return;
            }
            _state = State::off;
            port = _port;
        }
        Logging::info("UPNP: removing the forwarding of UDP {}", port);
#ifdef _WIN32
        // Detached and touching nothing shared: on quitting the game nobody should wait for a
        // slow router. If it does not get through, the router keeps a harmless mapping that
        // the next open() simply overwrites.
        std::thread([port]() {
            std::string error;
            changeMapping(port, false, {}, error);
        }).detach();
#endif
    }

    void update()
    {
        if (_worker.thread.joinable() && getState() != State::working)
        {
            _worker.thread.join();
        }
        std::vector<Report> reports;
        bool announce = false;
        State state;
        {
            std::lock_guard lock(_mutex);
            reports.swap(_reports);
            announce = _announce;
            _announce = false;
            state = _state;
        }
        for (const auto& r : reports)
        {
            if (r.warning)
            {
                Logging::warn("{}", r.line);
            }
            else
            {
                Logging::info("{}", r.line);
            }
        }
        if (announce && (state == State::open || state == State::failed))
        {
            Ui::Windows::Error::openChatMessage("", state == State::open ? StringIds::upnp_opened : StringIds::upnp_failed);
        }
    }
}

#pragma once

#include <cstdint>

// Multiplayer edition: ask the router to forward the game port to this machine (UPnP).
//
// Only needed when the host plays over the plain internet without a VPN; over Radmin VPN or
// in a LAN it changes nothing. Off by default and switched in the network menu (config key
// mpUpnp). Talking to the router can take seconds, so it runs on a worker thread; results are
// logged and shown by update() on the main thread.
namespace OpenLoco::Network::Upnp
{
    enum class State : uint8_t
    {
        off,
        working,
        open,
        failed,
    };

    void open(uint16_t port);
    void close();
    void update();
    State getState();
}
